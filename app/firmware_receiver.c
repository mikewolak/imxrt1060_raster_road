/*
 * Firmware Receiver - TCP server for receiving firmware over network
 * Receives firmware binary, verifies CRC, and writes to SD card as bootable image
 */

#include "firmware_receiver.h"
#include "sd_boot_writer.h"
#include "sd_manager.h"
#include "fsl_debug_console.h"
#include "fsl_sd.h"
#include "lwip/tcp.h"
#include "sdram.h"
#include <string.h>

/* External SD card object from sdmmc_config */
extern sd_card_t g_sd;

/* Sector buffer for dump operations */
AT_NONCACHEABLE_SECTION_ALIGN(static uint8_t s_dumpSectorBuffer[512], 32);

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Protocol states */
typedef enum {
    STATE_IDLE = 0,
    STATE_WAIT_HEADER,
    STATE_RECEIVING,
    STATE_TRANSFER_COMPLETE,  /* Data received, ready to process */
    STATE_VERIFY,
    STATE_WRITING,
    STATE_DONE,
    STATE_ERROR,
    STATE_DUMPING,            /* Reading SD and sending to host */
    STATE_RAW_WRITE,          /* RAW mode: write data directly to SD */
} recv_state_t;

/* DUMP command: "DUMP" followed by 4-byte sector count (little-endian) */
#define DUMP_CMD_MAGIC      0x504D5544  /* "DUMP" */
#define DUMP_SECTOR_SIZE    512
#define DUMP_DEFAULT_COUNT  16          /* Default: read 16 sectors (8KB) */

/* RAW command: "RAW!" followed by 4-byte size - writes raw data to SD */
#define RAW_CMD_MAGIC       0x21574152  /* "RAW!" */

/* Context */
typedef struct {
    recv_state_t state;
    sd_boot_firmware_header_t header;
    uint32_t header_received;
    uint32_t data_received;
    uint8_t *buffer;
    uint32_t start_time_ms;
    bool header_valid;
    bool raw_mode;            /* RAW command: write directly to SD without IVT/boot_data */
    uint32_t raw_size;        /* RAW mode: total size to receive */
    /* For DUMP command */
    uint32_t dump_sector_count;
    uint32_t dump_sectors_sent;
} firmware_recv_ctx_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/

static struct tcp_pcb *s_listen_pcb = NULL;
static struct tcp_pcb *s_client_pcb = NULL;
static firmware_recv_ctx_t s_ctx;
static bool s_initialized = false;

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static uint32_t get_time_ms(void);
static err_t fw_recv_accept(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t fw_recv_callback(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static void fw_recv_err(void *arg, err_t err);
static err_t fw_recv_poll(void *arg, struct tcp_pcb *tpcb);
static void fw_recv_close_client(void);
static void fw_send_response(struct tcp_pcb *pcb, const char *resp);
static void fw_process_complete(struct tcp_pcb *pcb);

/*******************************************************************************
 * Code
 ******************************************************************************/

static uint32_t get_time_ms(void)
{
    extern uint32_t Timer_GetUs(void);
    return Timer_GetUs() / 1000;
}

static void fw_send_response(struct tcp_pcb *pcb, const char *resp)
{
    if (pcb != NULL)
    {
        tcp_write(pcb, resp, strlen(resp), TCP_WRITE_FLAG_COPY);
        tcp_output(pcb);
    }
}

static void fw_recv_close_client(void)
{
    if (s_client_pcb != NULL)
    {
        tcp_arg(s_client_pcb, NULL);
        tcp_recv(s_client_pcb, NULL);
        tcp_err(s_client_pcb, NULL);
        tcp_poll(s_client_pcb, NULL, 0);
        tcp_close(s_client_pcb);
        s_client_pcb = NULL;
    }

    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.state = STATE_IDLE;
}

static void fw_process_complete(struct tcp_pcb *pcb)
{
    uint32_t calculated_crc;

    PRINTF("FW Recv: Transfer complete, %u bytes\r\n", s_ctx.data_received);

    /* Verify CRC32 */
    s_ctx.state = STATE_VERIFY;
    calculated_crc = SDBootWriter_CRC32(s_ctx.buffer, s_ctx.header.size);

    if (calculated_crc != s_ctx.header.crc32)
    {
        PRINTF("FW Recv: CRC mismatch! Got 0x%08X, expected 0x%08X\r\n",
               calculated_crc, s_ctx.header.crc32);
        fw_send_response(pcb, "ERR:CRC");
        s_ctx.state = STATE_ERROR;
        return;
    }

    PRINTF("FW Recv: CRC verified OK (0x%08X)\r\n", calculated_crc);

    /* Mark as ready for processing - actual write will happen in Task */
    s_ctx.state = STATE_TRANSFER_COMPLETE;
}

static err_t fw_recv_callback(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    (void)arg;

    if (err != ERR_OK || p == NULL)
    {
        if (p != NULL)
            pbuf_free(p);
        fw_recv_close_client();
        return ERR_OK;
    }

    /* Process all pbufs in chain */
    struct pbuf *q = p;

    while (q != NULL)
    {
        uint8_t *data = (uint8_t *)q->payload;
        uint32_t len = q->len;
        uint32_t offset = 0;

        while (offset < len)
        {
            if (s_ctx.state == STATE_WAIT_HEADER)
            {
                /* Accumulate header bytes */
                uint32_t header_remaining = sizeof(s_ctx.header) - s_ctx.header_received;
                uint32_t to_copy = (len - offset < header_remaining) ? (len - offset) : header_remaining;

                memcpy((uint8_t *)&s_ctx.header + s_ctx.header_received,
                       data + offset, to_copy);
                s_ctx.header_received += to_copy;
                offset += to_copy;

                /* Check for DUMP command (8 bytes: "DUMP" + sector count) */
                if (s_ctx.header_received >= 8 && s_ctx.header.magic == DUMP_CMD_MAGIC)
                {
                    /* Extract sector count from header.size field */
                    s_ctx.dump_sector_count = s_ctx.header.size;
                    if (s_ctx.dump_sector_count == 0 || s_ctx.dump_sector_count > 256)
                    {
                        s_ctx.dump_sector_count = DUMP_DEFAULT_COUNT;
                    }
                    s_ctx.dump_sectors_sent = 0;

                    PRINTF("FW Recv: DUMP command - reading %u sectors\r\n",
                           s_ctx.dump_sector_count);

                    s_ctx.state = STATE_DUMPING;
                    break;
                }

                /* Check for RAW command (8 bytes: "RAW!" + size) */
                if (s_ctx.header_received >= 8 && s_ctx.header.magic == RAW_CMD_MAGIC)
                {
                    s_ctx.raw_mode = true;
                    s_ctx.raw_size = s_ctx.header.size;
                    s_ctx.data_received = 0;
                    s_ctx.start_time_ms = get_time_ms();

                    if (s_ctx.raw_size == 0 || s_ctx.raw_size > FIRMWARE_BUFFER_SIZE)
                    {
                        PRINTF("FW Recv: RAW invalid size %u\r\n", s_ctx.raw_size);
                        fw_send_response(tpcb, "NAK:SIZE");
                        s_ctx.state = STATE_ERROR;
                        break;
                    }

                    PRINTF("FW Recv: RAW command - receiving %u bytes\r\n", s_ctx.raw_size);
                    s_ctx.header.size = s_ctx.raw_size;  /* Use same size field for receiving */
                    s_ctx.state = STATE_RECEIVING;
                    break;
                }

                /* Check if header complete */
                if (s_ctx.header_received >= sizeof(s_ctx.header))
                {
                    /* Validate header */
                    if (s_ctx.header.magic != SD_BOOT_FIRMWARE_MAGIC)
                    {
                        PRINTF("FW Recv: Invalid magic 0x%08X (expected 0x%08X)\r\n",
                               s_ctx.header.magic, SD_BOOT_FIRMWARE_MAGIC);
                        fw_send_response(tpcb, "NAK:MAGIC");
                        s_ctx.state = STATE_ERROR;
                        break;
                    }

                    if (s_ctx.header.size == 0 || s_ctx.header.size > FIRMWARE_BUFFER_SIZE)
                    {
                        PRINTF("FW Recv: Invalid size %u (max %u)\r\n",
                               s_ctx.header.size, FIRMWARE_BUFFER_SIZE);
                        fw_send_response(tpcb, "NAK:SIZE");
                        s_ctx.state = STATE_ERROR;
                        break;
                    }

                    PRINTF("FW Recv: Header OK - size=%u, entry=0x%X, crc=0x%08X\r\n",
                           s_ctx.header.size, s_ctx.header.entry_offset,
                           s_ctx.header.crc32);

                    s_ctx.header_valid = true;
                    s_ctx.data_received = 0;
                    s_ctx.start_time_ms = get_time_ms();
                    s_ctx.state = STATE_RECEIVING;

                    fw_send_response(tpcb, "ACK");
                }
            }
            else if (s_ctx.state == STATE_RECEIVING)
            {
                /* Receive firmware data */
                uint32_t remaining = s_ctx.header.size - s_ctx.data_received;
                uint32_t available = len - offset;
                uint32_t to_copy = (available < remaining) ? available : remaining;

                memcpy(s_ctx.buffer + s_ctx.data_received, data + offset, to_copy);
                s_ctx.data_received += to_copy;
                offset += to_copy;

                /* Progress every 256KB */
                static uint32_t last_progress = 0;
                if ((s_ctx.data_received / (256 * 1024)) != last_progress)
                {
                    last_progress = s_ctx.data_received / (256 * 1024);
                    PRINTF("FW Recv: %u KB received...\r\n", s_ctx.data_received / 1024);
                }

                /* Check if complete */
                if (s_ctx.data_received >= s_ctx.header.size)
                {
                    if (s_ctx.raw_mode)
                    {
                        /* RAW mode: skip CRC, go directly to raw write */
                        PRINTF("FW Recv: RAW transfer complete, %u bytes\r\n", s_ctx.data_received);
                        s_ctx.state = STATE_RAW_WRITE;
                    }
                    else
                    {
                        fw_process_complete(tpcb);
                    }
                }
            }
            else
            {
                /* Ignore data in other states */
                break;
            }
        }

        q = q->next;
    }

    tcp_recved(tpcb, p->tot_len);
    pbuf_free(p);

    return ERR_OK;
}

static void fw_recv_err(void *arg, err_t err)
{
    (void)arg;
    (void)err;

    PRINTF("FW Recv: Connection error %d\r\n", err);
    s_client_pcb = NULL;
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.state = STATE_IDLE;
}

static err_t fw_recv_poll(void *arg, struct tcp_pcb *tpcb)
{
    (void)arg;
    (void)tpcb;

    /* Check for timeout (60 seconds) */
    if (s_ctx.state == STATE_RECEIVING)
    {
        uint32_t elapsed = get_time_ms() - s_ctx.start_time_ms;
        if (elapsed > 60000)
        {
            PRINTF("FW Recv: Timeout\r\n");
            fw_send_response(tpcb, "ERR:TIMEOUT");
            s_ctx.state = STATE_ERROR;
            fw_recv_close_client();
            return ERR_ABRT;
        }
    }

    return ERR_OK;
}

static err_t fw_recv_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;

    if (err != ERR_OK || newpcb == NULL)
    {
        return ERR_VAL;
    }

    /* Only one client at a time */
    if (s_client_pcb != NULL)
    {
        PRINTF("FW Recv: Rejecting connection (busy)\r\n");
        tcp_abort(newpcb);
        return ERR_ABRT;
    }

    PRINTF("FW Recv: Client connected\r\n");

    s_client_pcb = newpcb;

    /* Set callbacks */
    tcp_arg(newpcb, NULL);
    tcp_recv(newpcb, fw_recv_callback);
    tcp_err(newpcb, fw_recv_err);
    tcp_poll(newpcb, fw_recv_poll, 4);  /* Poll every 2 seconds */

    tcp_nagle_disable(newpcb);

    /* Initialize context */
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.state = STATE_WAIT_HEADER;
    s_ctx.buffer = (uint8_t *)FIRMWARE_BUFFER_ADDR;

    return ERR_OK;
}

bool FirmwareReceiver_Init(void)
{
    err_t err;

    if (s_initialized)
    {
        return true;
    }

    PRINTF("FW Recv: Initializing on port %d...\r\n", FIRMWARE_RECEIVER_PORT);

    /* Initialize SD boot writer */
    SDBootWriter_Init();

    /* Create listening PCB */
    s_listen_pcb = tcp_new();
    if (s_listen_pcb == NULL)
    {
        PRINTF("FW Recv: Failed to create PCB\r\n");
        return false;
    }

    /* Bind to port */
    err = tcp_bind(s_listen_pcb, IP_ADDR_ANY, FIRMWARE_RECEIVER_PORT);
    if (err != ERR_OK)
    {
        PRINTF("FW Recv: Failed to bind port %d (err=%d)\r\n",
               FIRMWARE_RECEIVER_PORT, err);
        tcp_close(s_listen_pcb);
        s_listen_pcb = NULL;
        return false;
    }

    /* Start listening */
    struct tcp_pcb *listen_pcb = tcp_listen(s_listen_pcb);
    if (listen_pcb == NULL)
    {
        PRINTF("FW Recv: Failed to listen\r\n");
        tcp_close(s_listen_pcb);
        s_listen_pcb = NULL;
        return false;
    }
    s_listen_pcb = listen_pcb;

    tcp_accept(s_listen_pcb, fw_recv_accept);

    s_initialized = true;
    PRINTF("FW Recv: Ready - listening on port %d\r\n", FIRMWARE_RECEIVER_PORT);
    PRINTF("FW Recv: Buffer at 0x%08X (%u MB)\r\n",
           FIRMWARE_BUFFER_ADDR, FIRMWARE_BUFFER_SIZE / (1024 * 1024));

    return true;
}

void FirmwareReceiver_Task(void)
{
    sd_boot_writer_result_t result;

    /* Handle deferred write operation (called from main loop, not callback) */
    if (s_ctx.state == STATE_TRANSFER_COMPLETE)
    {
        PRINTF("FW Recv: Processing write from main loop...\r\n");

        /* Check SD card is mounted - if so, unmount FS for raw access */
        if (SDManager_IsMounted())
        {
            PRINTF("FW Recv: Unmounting filesystem for raw access...\r\n");
            SDManager_UnmountFS();
        }

        /* Check SD card is ready for raw access */
        if (!SDManager_IsCardReady())
        {
            PRINTF("FW Recv: SD card not ready! State=%d\r\n", SDManager_GetState());
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:NOSD");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Write boot image to SD card */
        s_ctx.state = STATE_WRITING;
        PRINTF("FW Recv: Writing boot image to SD card...\r\n");

        result = SDBootWriter_Write(
            s_ctx.buffer,
            s_ctx.header.size,
            s_ctx.header.entry_offset,
            s_ctx.header.load_addr);

        if (result != kSDBootWriter_Success)
        {
            PRINTF("FW Recv: Write failed with error %d\r\n", result);
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:WR");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Verify what was written */
        PRINTF("FW Recv: Verifying...\r\n");
        result = SDBootWriter_Verify(s_ctx.buffer, s_ctx.header.size);

        if (result != kSDBootWriter_Success)
        {
            PRINTF("FW Recv: Verify failed with error %d\r\n", result);
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:VFY");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Success! */
        uint32_t elapsed = get_time_ms() - s_ctx.start_time_ms;
        uint32_t speed_kbps = (elapsed > 0) ? (s_ctx.header.size * 1000) / (elapsed * 1024) : 0;

        PRINTF("FW Recv: SUCCESS! %u bytes in %u ms (%u KB/s)\r\n",
               s_ctx.header.size, elapsed, speed_kbps);

        if (s_client_pcb) fw_send_response(s_client_pcb, "OK!");
        s_ctx.state = STATE_DONE;
    }

    /* Handle dump operation */
    if (s_ctx.state == STATE_DUMPING)
    {
        status_t status;

        /* Check SD card is ready */
        if (!SDManager_IsCardReady())
        {
            PRINTF("FW Recv: SD card not ready for dump\r\n");
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:NOSD");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Read and send sectors */
        while (s_ctx.dump_sectors_sent < s_ctx.dump_sector_count)
        {
            /* Read one sector */
            status = SD_ReadBlocks(&g_sd, s_dumpSectorBuffer, s_ctx.dump_sectors_sent, 1);
            if (status != kStatus_Success)
            {
                PRINTF("FW Recv: Read failed at sector %u: %d\r\n",
                       s_ctx.dump_sectors_sent, status);
                if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:READ");
                s_ctx.state = STATE_ERROR;
                return;
            }

            /* Send sector data over TCP */
            if (s_client_pcb != NULL)
            {
                err_t err = tcp_write(s_client_pcb, s_dumpSectorBuffer, DUMP_SECTOR_SIZE,
                                      TCP_WRITE_FLAG_COPY);
                if (err != ERR_OK)
                {
                    PRINTF("FW Recv: TCP write failed: %d\r\n", err);
                    s_ctx.state = STATE_ERROR;
                    return;
                }
                tcp_output(s_client_pcb);
            }

            s_ctx.dump_sectors_sent++;

            /* Progress log */
            if ((s_ctx.dump_sectors_sent & 0x7) == 0)
            {
                PRINTF("FW Recv: Sent %u/%u sectors\r\n",
                       s_ctx.dump_sectors_sent, s_ctx.dump_sector_count);
            }
        }

        PRINTF("FW Recv: Dump complete - sent %u sectors (%u bytes)\r\n",
               s_ctx.dump_sectors_sent, s_ctx.dump_sectors_sent * DUMP_SECTOR_SIZE);
        s_ctx.state = STATE_DONE;
    }

    /* Handle RAW write operation */
    if (s_ctx.state == STATE_RAW_WRITE)
    {
        status_t status;
        uint32_t sectors_needed;
        uint32_t elapsed;
        uint32_t speed_kbps;

        PRINTF("FW Recv: RAW write - processing %u bytes...\r\n", s_ctx.data_received);

        /* Unmount filesystem if mounted */
        if (SDManager_IsMounted())
        {
            PRINTF("FW Recv: Unmounting filesystem for raw access...\r\n");
            SDManager_UnmountFS();
        }

        /* Check SD card is ready */
        if (!SDManager_IsCardReady())
        {
            PRINTF("FW Recv: SD card not ready!\r\n");
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:NOSD");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Calculate sectors needed (round up) */
        sectors_needed = (s_ctx.data_received + 511) / 512;
        PRINTF("FW Recv: Writing %u sectors to SD card...\r\n", sectors_needed);

        /* Write directly to sector 0 */
        status = SD_WriteBlocks(&g_sd, s_ctx.buffer, 0, sectors_needed);
        if (status != kStatus_Success)
        {
            PRINTF("FW Recv: RAW write failed: %d\r\n", status);
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:WR");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Verify by reading back */
        PRINTF("FW Recv: Verifying...\r\n");
        status = SD_ReadBlocks(&g_sd, s_dumpSectorBuffer, 0, 1);
        if (status != kStatus_Success)
        {
            PRINTF("FW Recv: Verify read failed: %d\r\n", status);
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:VFY");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Compare first sector */
        if (memcmp(s_dumpSectorBuffer, s_ctx.buffer, 512) != 0)
        {
            PRINTF("FW Recv: Verify mismatch!\r\n");
            if (s_client_pcb) fw_send_response(s_client_pcb, "ERR:VFY");
            s_ctx.state = STATE_ERROR;
            return;
        }

        /* Success! */
        elapsed = get_time_ms() - s_ctx.start_time_ms;
        speed_kbps = (elapsed > 0) ? (s_ctx.data_received * 1000) / (elapsed * 1024) : 0;

        PRINTF("FW Recv: RAW write SUCCESS! %u bytes in %u ms (%u KB/s)\r\n",
               s_ctx.data_received, elapsed, speed_kbps);

        if (s_client_pcb) fw_send_response(s_client_pcb, "OK!");
        s_ctx.state = STATE_DONE;
    }
}

firmware_receiver_state_t FirmwareReceiver_GetState(void)
{
    switch (s_ctx.state)
    {
        case STATE_IDLE:
        case STATE_WAIT_HEADER:
            return kFwRecv_Idle;
        case STATE_RECEIVING:
            return kFwRecv_ReceivingData;
        case STATE_TRANSFER_COMPLETE:
        case STATE_VERIFY:
            return kFwRecv_Verifying;
        case STATE_WRITING:
            return kFwRecv_Writing;
        case STATE_DONE:
            return kFwRecv_Complete;
        case STATE_ERROR:
        default:
            return kFwRecv_Error;
    }
}

void FirmwareReceiver_GetStats(firmware_receiver_stats_t *stats)
{
    if (stats == NULL)
        return;

    stats->bytesReceived = s_ctx.data_received;
    stats->totalSize = s_ctx.header.size;
    stats->startTimeMs = s_ctx.start_time_ms;
    stats->elapsedMs = get_time_ms() - s_ctx.start_time_ms;
    stats->state = FirmwareReceiver_GetState();
}

bool FirmwareReceiver_IsBusy(void)
{
    return (s_ctx.state != STATE_IDLE && s_ctx.state != STATE_DONE &&
            s_ctx.state != STATE_ERROR);
}

void FirmwareReceiver_Abort(void)
{
    if (s_client_pcb != NULL)
    {
        fw_send_response(s_client_pcb, "ERR:ABORT");
        fw_recv_close_client();
    }
}
