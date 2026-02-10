/*
 * TCP/IP Performance Test Server for MIMXRT1060-EVK
 * Receives data into SDRAM, calculates CRC32, reports back
 */

#include "tcp_test.h"
#include "fsl_debug_console.h"
#include "fsl_gpt.h"
#include "lwip/tcp.h"
#include "lwip/timeouts.h"
#include "board.h"
#include "sdram.h"
#include <string.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* CRC32 PKZIP polynomial (reversed) */
#define CRC32_POLYNOMIAL     0xEDB88320U

/* Test state */
typedef enum {
    TEST_STATE_IDLE,
    TEST_STATE_RECEIVING,
    TEST_STATE_COMPLETE,
    TEST_STATE_ERROR
} test_state_t;

/* Test context */
typedef struct {
    test_state_t state;
    uint32_t total_size;
    uint32_t block_size;
    uint32_t received;
    uint32_t *sdram_ptr;
    uint32_t start_time;
    uint32_t crc32;
    uint8_t error_code;
    bool aborted;
} tcp_test_ctx_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/

static struct tcp_pcb *s_listen_pcb = NULL;
static struct tcp_pcb *s_client_pcb = NULL;
static tcp_test_ctx_t s_ctx;
static bool s_initialized = false;

/* Debug: Track initialization progress (check via GDB) */
volatile uint32_t g_tcp_init_step = 0;  /* 0=not called, 1=enter, 2=crc done, 3=new ok, 4=bind ok, 5=listen ok, 6=done */
volatile err_t g_tcp_init_err = 0;      /* Last error code */
volatile uint32_t g_tcp_accept_count = 0;  /* Number of accept callbacks */
volatile uint32_t g_tcp_recv_count = 0;    /* Number of recv callbacks */

/* CRC32 lookup table */
static uint32_t s_crc32_table[256];

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static void crc32_build_table(void);
static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len);
static uint32_t get_time_ms(void);
static err_t tcp_test_accept(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t tcp_test_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static void tcp_test_err(void *arg, err_t err);
static err_t tcp_test_poll(void *arg, struct tcp_pcb *tpcb);
static void tcp_test_send_response(struct tcp_pcb *pcb, uint8_t rsp, uint32_t val1, uint32_t val2);
static void tcp_test_send_error(struct tcp_pcb *pcb, uint8_t error_code);
static void tcp_test_close_client(void);

/*******************************************************************************
 * Code
 ******************************************************************************/

static void crc32_build_table(void)
{
    for (uint32_t i = 0; i < 256; i++)
    {
        uint32_t crc = i;
        for (int j = 0; j < 8; j++)
        {
            crc = (crc >> 1) ^ ((crc & 1) ? CRC32_POLYNOMIAL : 0);
        }
        s_crc32_table[i] = crc;
    }
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
    while (len--)
    {
        crc = (crc >> 8) ^ s_crc32_table[(crc ^ *data++) & 0xFF];
    }
    return crc;
}

static uint32_t get_time_ms(void)
{
    /* Use GPT2 timer (initialized in main.c) */
    extern uint32_t Timer_GetUs(void);
    return Timer_GetUs() / 1000;
}

static void tcp_test_send_response(struct tcp_pcb *pcb, uint8_t rsp, uint32_t val1, uint32_t val2)
{
    uint8_t buf[9];
    buf[0] = rsp;
    buf[1] = (val1 >> 0) & 0xFF;
    buf[2] = (val1 >> 8) & 0xFF;
    buf[3] = (val1 >> 16) & 0xFF;
    buf[4] = (val1 >> 24) & 0xFF;
    buf[5] = (val2 >> 0) & 0xFF;
    buf[6] = (val2 >> 8) & 0xFF;
    buf[7] = (val2 >> 16) & 0xFF;
    buf[8] = (val2 >> 24) & 0xFF;

    tcp_write(pcb, buf, 9, TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);
}

static void tcp_test_send_error(struct tcp_pcb *pcb, uint8_t error_code)
{
    uint8_t buf[2];
    buf[0] = TCP_RSP_ERROR;
    buf[1] = error_code;

    tcp_write(pcb, buf, 2, TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);
}

static void tcp_test_send_ack(struct tcp_pcb *pcb)
{
    uint8_t buf[1];
    buf[0] = TCP_RSP_ACK;

    tcp_write(pcb, buf, 1, TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);
}

static void tcp_test_close_client(void)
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

    /* Reset state */
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.state = TEST_STATE_IDLE;
}

static err_t tcp_test_poll(void *arg, struct tcp_pcb *tpcb)
{
    (void)arg;

    /* Check for timeout during receive */
    if (s_ctx.state == TEST_STATE_RECEIVING)
    {
        uint32_t now = get_time_ms();
        if ((now - s_ctx.start_time) > TCP_TEST_TIMEOUT_MS)
        {
            PRINTF("TCP Test: Timeout waiting for data\r\n");
            tcp_test_send_error(tpcb, TCP_ERR_TIMEOUT);
            s_ctx.state = TEST_STATE_ERROR;
            s_ctx.error_code = TCP_ERR_TIMEOUT;
            tcp_test_close_client();
            return ERR_ABRT;
        }
    }

    return ERR_OK;
}

static void tcp_test_err(void *arg, err_t err)
{
    (void)arg;
    PRINTF("TCP Test: Connection error %d\r\n", err);

    s_client_pcb = NULL;  /* PCB already freed by lwIP */
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.state = TEST_STATE_IDLE;
}

static err_t tcp_test_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    (void)arg;

    if (err != ERR_OK || p == NULL)
    {
        /* Connection closed */
        if (p != NULL)
        {
            pbuf_free(p);
        }
        PRINTF("TCP Test: Client disconnected\r\n");
        tcp_test_close_client();
        return ERR_OK;
    }

    /* Process received data */
    uint8_t *data = (uint8_t *)p->payload;
    uint16_t len = p->tot_len;

    /* Handle command based on state */
    if (s_ctx.state == TEST_STATE_IDLE)
    {
        /* Expect START command */
        if (len >= 9 && data[0] == TCP_CMD_START)
        {
            s_ctx.total_size = data[1] | (data[2] << 8) | (data[3] << 16) | (data[4] << 24);
            s_ctx.block_size = data[5] | (data[6] << 8) | (data[7] << 16) | (data[8] << 24);

            /* Validate parameters */
            if (s_ctx.total_size > TCP_TEST_MAX_SIZE)
            {
                PRINTF("TCP Test: Size %u too large (max %u)\r\n", s_ctx.total_size, TCP_TEST_MAX_SIZE);
                tcp_test_send_error(tpcb, TCP_ERR_SIZE_TOO_LARGE);
                pbuf_free(p);
                return ERR_OK;
            }

            /* Use SDRAM for test buffer */
            s_ctx.sdram_ptr = (uint32_t *)SDRAM_BASE_ADDRESS;
            s_ctx.received = 0;
            s_ctx.crc32 = 0xFFFFFFFF;
            s_ctx.start_time = get_time_ms();
            s_ctx.state = TEST_STATE_RECEIVING;
            s_ctx.aborted = false;

            PRINTF("TCP Test: START total=%u block=%u\r\n", s_ctx.total_size, s_ctx.block_size);
            tcp_test_send_ack(tpcb);
        }
        else if (len >= 1 && data[0] == TCP_CMD_ABORT)
        {
            PRINTF("TCP Test: ABORT received (idle)\r\n");
            tcp_test_send_ack(tpcb);
        }
        else
        {
            PRINTF("TCP Test: Protocol error in IDLE state\r\n");
            tcp_test_send_error(tpcb, TCP_ERR_PROTOCOL);
        }
    }
    else if (s_ctx.state == TEST_STATE_RECEIVING)
    {
        /* Check for ABORT */
        if (len >= 1 && data[0] == TCP_CMD_ABORT)
        {
            PRINTF("TCP Test: ABORT received\r\n");
            s_ctx.aborted = true;
            s_ctx.state = TEST_STATE_IDLE;
            tcp_test_send_ack(tpcb);
            pbuf_free(p);
            return ERR_OK;
        }

        /* Check for END */
        if (len >= 1 && data[0] == TCP_CMD_END)
        {
            /* Calculate final CRC */
            s_ctx.crc32 ^= 0xFFFFFFFF;
            uint32_t elapsed = get_time_ms() - s_ctx.start_time;

            PRINTF("TCP Test: END received=%u crc=0x%08X time=%ums\r\n",
                   s_ctx.received, s_ctx.crc32, elapsed);

            /* Send CRC result */
            tcp_test_send_response(tpcb, TCP_RSP_CRC, s_ctx.crc32, elapsed);
            s_ctx.state = TEST_STATE_IDLE;
            pbuf_free(p);
            return ERR_OK;
        }

        /* Expect DATA command */
        if (len >= 5 && data[0] == TCP_CMD_DATA)
        {
            uint32_t block_len = data[1] | (data[2] << 8) | (data[3] << 16) | (data[4] << 24);
            uint8_t *block_data = &data[5];
            uint32_t data_in_pbuf = len - 5;

            /* Process data from this pbuf */
            if (data_in_pbuf > 0)
            {
                /* Copy to SDRAM */
                uint8_t *dest = (uint8_t *)s_ctx.sdram_ptr + s_ctx.received;
                uint32_t to_copy = (data_in_pbuf < block_len) ? data_in_pbuf : block_len;

                if (s_ctx.received + to_copy <= s_ctx.total_size)
                {
                    memcpy(dest, block_data, to_copy);

                    /* Update CRC */
                    s_ctx.crc32 = crc32_update(s_ctx.crc32, block_data, to_copy);
                    s_ctx.received += to_copy;
                }
            }

            /* Handle chained pbufs */
            struct pbuf *q = p->next;
            while (q != NULL && s_ctx.received < s_ctx.total_size)
            {
                uint8_t *dest = (uint8_t *)s_ctx.sdram_ptr + s_ctx.received;
                uint32_t to_copy = q->len;

                if (s_ctx.received + to_copy > s_ctx.total_size)
                {
                    to_copy = s_ctx.total_size - s_ctx.received;
                }

                memcpy(dest, q->payload, to_copy);
                s_ctx.crc32 = crc32_update(s_ctx.crc32, q->payload, to_copy);
                s_ctx.received += to_copy;

                q = q->next;
            }

            /* Reset timeout on data receive */
            s_ctx.start_time = get_time_ms();
        }
        else
        {
            /* Raw data without header - just accumulate */
            struct pbuf *q = p;
            while (q != NULL && s_ctx.received < s_ctx.total_size)
            {
                uint8_t *dest = (uint8_t *)s_ctx.sdram_ptr + s_ctx.received;
                uint32_t to_copy = q->len;

                if (s_ctx.received + to_copy > s_ctx.total_size)
                {
                    to_copy = s_ctx.total_size - s_ctx.received;
                }

                memcpy(dest, q->payload, to_copy);
                s_ctx.crc32 = crc32_update(s_ctx.crc32, q->payload, to_copy);
                s_ctx.received += to_copy;

                q = q->next;
            }

            s_ctx.start_time = get_time_ms();
        }
    }

    /* Acknowledge received data */
    tcp_recved(tpcb, p->tot_len);
    pbuf_free(p);

    return ERR_OK;
}

static err_t tcp_test_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;

    g_tcp_accept_count++;  /* Debug counter */

    if (err != ERR_OK || newpcb == NULL)
    {
        return ERR_VAL;
    }

    /* Only allow one client at a time */
    if (s_client_pcb != NULL)
    {
        PRINTF("TCP Test: Rejecting connection - busy\r\n");
        tcp_abort(newpcb);
        return ERR_ABRT;
    }

    PRINTF("TCP Test: Client connected\r\n");

    s_client_pcb = newpcb;

    /* Set up callbacks */
    tcp_arg(newpcb, NULL);
    tcp_recv(newpcb, tcp_test_recv);
    tcp_err(newpcb, tcp_test_err);
    tcp_poll(newpcb, tcp_test_poll, 2);  /* Poll every 1 second */

    /* Set socket options for better performance */
    tcp_nagle_disable(newpcb);

    /* Reset state */
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_ctx.state = TEST_STATE_IDLE;

    return ERR_OK;
}

bool TcpTest_Init(void)
{
    g_tcp_init_step = 1;  /* Entered function */

    if (s_initialized)
    {
        PRINTF("TCP Test: Already initialized\r\n");
        return true;
    }

    PRINTF("TCP Test: Initializing...\r\n");

    /* Build CRC32 table */
    crc32_build_table();
    g_tcp_init_step = 2;  /* CRC table done */

    /* Create listening PCB */
    PRINTF("TCP Test: Creating PCB...\r\n");
    s_listen_pcb = tcp_new();
    if (s_listen_pcb == NULL)
    {
        g_tcp_init_err = -1;  /* Allocation failed */
        PRINTF("TCP Test: FAILED to create PCB (memp alloc failed)\r\n");
        return false;
    }
    g_tcp_init_step = 3;  /* tcp_new succeeded */
    PRINTF("TCP Test: PCB created at %p\r\n", (void*)s_listen_pcb);

    /* Bind to port */
    PRINTF("TCP Test: Binding to port %d...\r\n", TCP_TEST_PORT);
    err_t err = tcp_bind(s_listen_pcb, IP_ADDR_ANY, TCP_TEST_PORT);
    if (err != ERR_OK)
    {
        g_tcp_init_err = err;
        PRINTF("TCP Test: FAILED to bind, err=%d\r\n", err);
        tcp_close(s_listen_pcb);
        s_listen_pcb = NULL;
        return false;
    }
    g_tcp_init_step = 4;  /* tcp_bind succeeded */
    PRINTF("TCP Test: Bound successfully\r\n");

    /* Start listening */
    PRINTF("TCP Test: Starting listen...\r\n");
    struct tcp_pcb *listen_pcb = tcp_listen(s_listen_pcb);
    if (listen_pcb == NULL)
    {
        g_tcp_init_err = -2;  /* Listen alloc failed */
        PRINTF("TCP Test: FAILED to listen (memp alloc for listen PCB failed)\r\n");
        tcp_close(s_listen_pcb);
        s_listen_pcb = NULL;
        return false;
    }
    g_tcp_init_step = 5;  /* tcp_listen succeeded */
    s_listen_pcb = listen_pcb;
    PRINTF("TCP Test: Listen PCB at %p\r\n", (void*)s_listen_pcb);

    tcp_accept(s_listen_pcb, tcp_test_accept);

    s_initialized = true;
    g_tcp_init_step = 6;  /* Fully initialized */
    PRINTF("TCP Test: Server ready - listening on port %d\r\n", TCP_TEST_PORT);

    return true;
}

void TcpTest_Task(void)
{
    /* Nothing to do - all handled by callbacks */
}

bool TcpTest_IsConnected(void)
{
    return (s_client_pcb != NULL);
}

void TcpTest_GetStats(uint32_t *received, uint32_t *total)
{
    if (received) *received = s_ctx.received;
    if (total) *total = s_ctx.total_size;
}
