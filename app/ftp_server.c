/*
 * FTP Server for lwIP + FatFS on i.MX RT1060-EVK
 * Port of github.com/mikewolak/ftpserver to lwIP raw API
 *
 * Single-client, callback-driven implementation
 */

#include "ftp_server.h"
#include "sdcard_manager.h"
#include "sd_manager.h"
#include "fsl_sd.h"
#include "fsl_sd_disk.h"
#include "fsl_debug_console.h"

/* Extern declaration for SD card (defined in fsl_sd_disk.c) */
extern sd_card_t g_sd;
#include "lwip/tcp.h"
#include "lwip/ip_addr.h"
#include "ff.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* CRC32 PKZIP polynomial (reversed) */
#define CRC32_POLYNOMIAL     0xEDB88320U

/* Maximum response buffer */
#define MAX_RESPONSE         512

/* Data transfer chunk size */
#define DATA_CHUNK_SIZE      1460  /* TCP MSS */

/*******************************************************************************
 * Types
 ******************************************************************************/

/* FTP client session */
typedef struct {
    /* Control connection */
    struct tcp_pcb *ctrl_pcb;
    char cmd_buffer[FTP_CMD_BUFFER_SIZE];
    uint16_t cmd_len;

    /* Data connection */
    struct tcp_pcb *data_pcb;       /* Active data PCB (PASV listen or PORT connect) */
    struct tcp_pcb *data_conn_pcb;  /* Connected data PCB */

    /* State */
    ftp_state_t state;
    int transfer_mode;              /* TRANSFER_MODE_NONE/PORT/PASV */

    /* Directories (matching original) */
    char current_dir[FTP_MAX_PATH];

    /* PORT mode info */
    ip_addr_t data_ip;
    uint16_t data_port;

    /* Transfer state */
    FIL file;
    DIR dir;
    bool file_open;
    bool dir_open;
    char transfer_path[FTP_MAX_PATH];
    uint32_t transfer_offset;
    uint32_t transfer_start_us;     /* Start time for speed calculation */
    bool nlst_mode;                 /* true for NLST, false for LIST */

    /* Statistics */
    ftp_stats_t stats;

    /* CRC32 for current transfer */
    uint32_t crc32;
} ftp_session_t;

/*******************************************************************************
 * Variables
 ******************************************************************************/

static struct tcp_pcb *s_listen_pcb = NULL;
static ftp_session_t s_session;
static bool s_initialized = false;
static char s_root_dir[FTP_MAX_PATH] = "/";
static uint16_t s_pasv_port = FTP_DATA_PORT_BASE;

/* CRC32 lookup table */
static uint32_t s_crc32_table[256];

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static void crc32_build_table(void);
static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len);

/* Timer function from main.c for transfer timing */
extern uint32_t Timer_GetUs(void);

/* Format transfer speed with auto-scaling units (B/s, KB/s, MB/s) */
static void ftp_format_speed(uint32_t bytes, uint32_t elapsed_us, char *buf, size_t bufsize)
{
    if (elapsed_us == 0) {
        snprintf(buf, bufsize, "N/A");
        return;
    }
    /* Calculate bytes per second: (bytes * 1000000) / elapsed_us */
    uint64_t bytes_per_sec = ((uint64_t)bytes * 1000000ULL) / elapsed_us;

    if (bytes_per_sec >= 1048576) {  /* >= 1 MB/s */
        snprintf(buf, bufsize, "%u.%02u MB/s",
                 (unsigned)(bytes_per_sec / 1048576),
                 (unsigned)((bytes_per_sec % 1048576) * 100 / 1048576));
    } else if (bytes_per_sec >= 1024) {  /* >= 1 KB/s */
        snprintf(buf, bufsize, "%u.%02u KB/s",
                 (unsigned)(bytes_per_sec / 1024),
                 (unsigned)((bytes_per_sec % 1024) * 100 / 1024));
    } else {
        snprintf(buf, bufsize, "%u B/s", (unsigned)bytes_per_sec);
    }
}

static void ftp_send_response(struct tcp_pcb *pcb, int code, const char *message);
static void ftp_send_response_fmt(struct tcp_pcb *pcb, int code, const char *fmt, ...);
static void ftp_process_command(const char *command, const char *arg);
static void ftp_close_data_connection(void);
static void ftp_close_client(void);

/* Command handlers (matching original commands.c) */
static void ftp_cmd_user(const char *arg);
static void ftp_cmd_pass(const char *arg);
static void ftp_cmd_syst(void);
static void ftp_cmd_feat(void);
static void ftp_cmd_opts(const char *arg);
static void ftp_cmd_pwd(void);
static void ftp_cmd_cwd(const char *arg);
static void ftp_cmd_cdup(void);
static void ftp_cmd_type(const char *arg);
static void ftp_cmd_port(const char *arg);
static void ftp_cmd_pasv(void);
static void ftp_cmd_list(const char *arg, bool nlst);
static void ftp_cmd_retr(const char *arg);
static void ftp_cmd_stor(const char *arg);
static void ftp_cmd_dele(const char *arg);
static void ftp_cmd_mkd(const char *arg);
static void ftp_cmd_rmd(const char *arg);
static void ftp_cmd_size(const char *arg);
static void ftp_cmd_xcrc(const char *arg);
static void ftp_cmd_xfmt(const char *arg);
static void ftp_cmd_xdmp(const char *arg);
static void ftp_cmd_quit(void);

/* lwIP callbacks */
static err_t ftp_ctrl_accept(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t ftp_ctrl_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static void ftp_ctrl_err(void *arg, err_t err);

static err_t ftp_data_accept(void *arg, struct tcp_pcb *newpcb, err_t err);
static err_t ftp_data_connected(void *arg, struct tcp_pcb *tpcb, err_t err);
static err_t ftp_data_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err);
static err_t ftp_data_sent(void *arg, struct tcp_pcb *tpcb, u16_t len);
static void ftp_data_err(void *arg, err_t err);

static void ftp_continue_list_transfer(void);
static void ftp_continue_retr_transfer(void);

/*******************************************************************************
 * CRC32 Implementation
 ******************************************************************************/

static void crc32_build_table(void)
{
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t crc = i;
        for (int j = 0; j < 8; j++) {
            crc = (crc >> 1) ^ ((crc & 1) ? CRC32_POLYNOMIAL : 0);
        }
        s_crc32_table[i] = crc;
    }
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
    while (len--) {
        crc = (crc >> 8) ^ s_crc32_table[(crc ^ *data++) & 0xFF];
    }
    return crc;
}

/*******************************************************************************
 * Response Helpers
 ******************************************************************************/

static void ftp_send_response(struct tcp_pcb *pcb, int code, const char *message)
{
    if (pcb == NULL) return;

    char response[MAX_RESPONSE];
    int len = snprintf(response, sizeof(response), "%d %s\r\n", code, message);

    tcp_write(pcb, response, len, TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);

    PRINTF("FTP: -> %d %s\r\n", code, message);
}

static void ftp_send_response_fmt(struct tcp_pcb *pcb, int code, const char *fmt, ...)
{
    if (pcb == NULL) return;

    char message[MAX_RESPONSE];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);

    ftp_send_response(pcb, code, message);
}

static void ftp_send_multiline(struct tcp_pcb *pcb, const char *response)
{
    if (pcb == NULL) return;

    tcp_write(pcb, response, strlen(response), TCP_WRITE_FLAG_COPY);
    tcp_output(pcb);
}

/*******************************************************************************
 * Path Utilities (matching original)
 ******************************************************************************/

/* Build full path from relative or absolute FTP path */
static void ftp_build_path(char *dest, size_t dest_size, const char *arg)
{
    if (arg[0] == '/') {
        /* Absolute path (relative to FTP root) */
        snprintf(dest, dest_size, "%s%s", s_root_dir, arg);
    } else {
        /* Relative path */
        snprintf(dest, dest_size, "%s/%s", s_session.current_dir, arg);
    }

    /* Remove trailing slash if present (except for root) */
    size_t len = strlen(dest);
    if (len > 1 && dest[len - 1] == '/') {
        dest[len - 1] = '\0';
    }
}

/* Get relative path for PWD response */
static void ftp_get_relative_path(char *dest, size_t dest_size)
{
    size_t root_len = strlen(s_root_dir);
    size_t curr_len = strlen(s_session.current_dir);

    if (curr_len < root_len) {
        strcpy(dest, "/");
    } else if (curr_len == root_len) {
        strcpy(dest, "/");
    } else {
        const char *rel = s_session.current_dir + root_len;
        if (rel[0] != '/') {
            dest[0] = '/';
            strncpy(dest + 1, rel, dest_size - 2);
        } else {
            strncpy(dest, rel, dest_size - 1);
        }
        dest[dest_size - 1] = '\0';
    }
}

/* Check if path is within root directory */
static bool ftp_path_is_valid(const char *path)
{
    return strncmp(path, s_root_dir, strlen(s_root_dir)) == 0;
}

/*******************************************************************************
 * Connection Management
 ******************************************************************************/

static void ftp_close_data_connection(void)
{
    if (s_session.data_conn_pcb != NULL) {
        tcp_arg(s_session.data_conn_pcb, NULL);
        tcp_recv(s_session.data_conn_pcb, NULL);
        tcp_sent(s_session.data_conn_pcb, NULL);
        tcp_err(s_session.data_conn_pcb, NULL);
        /* Use tcp_abort for immediate cleanup */
        tcp_abort(s_session.data_conn_pcb);
        s_session.data_conn_pcb = NULL;
    }

    if (s_session.data_pcb != NULL) {
        tcp_arg(s_session.data_pcb, NULL);
        tcp_accept(s_session.data_pcb, NULL);
        tcp_close(s_session.data_pcb);
        s_session.data_pcb = NULL;
    }

    if (s_session.file_open) {
        f_close(&s_session.file);
        s_session.file_open = false;
    }

    if (s_session.dir_open) {
        f_closedir(&s_session.dir);
        s_session.dir_open = false;
    }

    s_session.transfer_mode = TRANSFER_MODE_NONE;
}

static void ftp_close_client(void)
{
    ftp_close_data_connection();

    if (s_session.ctrl_pcb != NULL) {
        tcp_arg(s_session.ctrl_pcb, NULL);
        tcp_recv(s_session.ctrl_pcb, NULL);
        tcp_err(s_session.ctrl_pcb, NULL);
        /* Use tcp_abort to force immediate cleanup instead of graceful close */
        tcp_abort(s_session.ctrl_pcb);
        s_session.ctrl_pcb = NULL;
    }

    memset(&s_session, 0, sizeof(s_session));
    s_session.state = FTP_STATE_IDLE;
    strcpy(s_session.current_dir, s_root_dir);

    PRINTF("FTP: Client disconnected\r\n");
}

/*******************************************************************************
 * Command Handlers (matching original commands.c)
 ******************************************************************************/

static void ftp_cmd_user(const char *arg)
{
    (void)arg;
    /* Accept any username (matching original anonymous behavior) */
    ftp_send_response(s_session.ctrl_pcb, 331, "User name okay, need password");
    s_session.state = FTP_STATE_USER_OK;
}

static void ftp_cmd_pass(const char *arg)
{
    (void)arg;
    /* Accept any password (matching original) */
    ftp_send_response(s_session.ctrl_pcb, 230, "User logged in, proceed");
    s_session.state = FTP_STATE_LOGGED_IN;
}

static void ftp_cmd_syst(void)
{
    ftp_send_response(s_session.ctrl_pcb, 215, "UNIX Type: L8");
}

static void ftp_cmd_feat(void)
{
    /* List supported features (matching original) */
    const char *response = "211-Features:\r\n"
                          " UTF8\r\n"
                          " PASV\r\n"
                          " SIZE\r\n"
                          " XCRC\r\n"
                          " XFMT\r\n"
                          " XDMP\r\n"
                          "211 End\r\n";
    ftp_send_multiline(s_session.ctrl_pcb, response);
}

static void ftp_cmd_opts(const char *arg)
{
    if (strncmp(arg, "UTF8", 4) == 0) {
        ftp_send_response(s_session.ctrl_pcb, 200, "UTF8 option accepted");
    } else {
        ftp_send_response(s_session.ctrl_pcb, 501, "Option not supported");
    }
}

static void ftp_cmd_pwd(void)
{
    char rel_path[FTP_MAX_PATH];
    ftp_get_relative_path(rel_path, sizeof(rel_path));

    char response[MAX_RESPONSE];
    snprintf(response, sizeof(response), "257 \"%s\" is current directory\r\n", rel_path);
    ftp_send_multiline(s_session.ctrl_pcb, response);
}

static void ftp_cmd_cwd(const char *arg)
{
    if (strlen(arg) == 0) {
        ftp_send_response(s_session.ctrl_pcb, 250, "Directory successfully changed");
        return;
    }

    if (strcmp(arg, "/") == 0) {
        strcpy(s_session.current_dir, s_root_dir);
        ftp_send_response(s_session.ctrl_pcb, 250, "Directory successfully changed");
        return;
    }

    if (strcmp(arg, "..") == 0) {
        ftp_cmd_cdup();
        return;
    }

    char new_path[FTP_MAX_PATH];
    ftp_build_path(new_path, sizeof(new_path), arg);

    /* Check if within root */
    if (!ftp_path_is_valid(new_path)) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Access denied");
        return;
    }

    /* Check if directory exists */
    FILINFO fno;
    FRESULT fr = f_stat(new_path, &fno);
    if (fr != FR_OK || !(fno.fattrib & AM_DIR)) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Failed to change directory");
        return;
    }

    strcpy(s_session.current_dir, new_path);
    ftp_send_response(s_session.ctrl_pcb, 250, "Directory successfully changed");
}

static void ftp_cmd_cdup(void)
{
    /* Go to parent directory */
    char *last_slash = strrchr(s_session.current_dir, '/');
    if (last_slash != NULL && last_slash > s_session.current_dir) {
        *last_slash = '\0';

        /* Make sure we don't go above root */
        if (strlen(s_session.current_dir) < strlen(s_root_dir)) {
            strcpy(s_session.current_dir, s_root_dir);
        }
    } else {
        strcpy(s_session.current_dir, s_root_dir);
    }

    ftp_send_response(s_session.ctrl_pcb, 250, "Directory successfully changed");
}

static void ftp_cmd_type(const char *arg)
{
    if (arg[0] == 'A') {
        ftp_send_response(s_session.ctrl_pcb, 200, "Type set to A");
    } else if (arg[0] == 'I') {
        ftp_send_response(s_session.ctrl_pcb, 200, "Type set to I");
    } else {
        ftp_send_response(s_session.ctrl_pcb, 504, "Type not supported");
    }
}

static void ftp_cmd_port(const char *arg)
{
    /* Close any existing data connection */
    ftp_close_data_connection();

    /* Parse PORT command arguments (h1,h2,h3,h4,p1,p2) - matching original */
    unsigned int h1, h2, h3, h4, p1, p2;
    if (sscanf(arg, "%u,%u,%u,%u,%u,%u", &h1, &h2, &h3, &h4, &p1, &p2) != 6) {
        ftp_send_response(s_session.ctrl_pcb, 501, "Invalid PORT command");
        return;
    }

    if (h1 > 255 || h2 > 255 || h3 > 255 || h4 > 255 || p1 > 255 || p2 > 255) {
        ftp_send_response(s_session.ctrl_pcb, 501, "Invalid PORT command arguments");
        return;
    }

    /* Store data port (matching original: use actual client IP from control connection) */
    s_session.data_port = (p1 << 8) + p2;

    /* Get client IP from control connection (matching original fix) */
    if (s_session.ctrl_pcb != NULL) {
        ip_addr_copy(s_session.data_ip, s_session.ctrl_pcb->remote_ip);
    } else {
        IP4_ADDR(&s_session.data_ip, h1, h2, h3, h4);
    }

    s_session.transfer_mode = TRANSFER_MODE_PORT;

    PRINTF("FTP: PORT mode - %d.%d.%d.%d:%d\r\n",
           h1, h2, h3, h4, s_session.data_port);

    ftp_send_response(s_session.ctrl_pcb, 200, "PORT command successful");
}

static void ftp_cmd_pasv(void)
{
    /* Close any existing data connection */
    ftp_close_data_connection();

    /* Create listening PCB for data connection */
    s_session.data_pcb = tcp_new();
    if (s_session.data_pcb == NULL) {
        PRINTF("FTP: PASV tcp_new failed\r\n");
        ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
        return;
    }

    /* Bind to next available PASV port */
    err_t err = tcp_bind(s_session.data_pcb, IP_ADDR_ANY, s_pasv_port);
    if (err != ERR_OK) {
        PRINTF("FTP: PASV tcp_bind port %d failed: %d\r\n", s_pasv_port, err);
        tcp_close(s_session.data_pcb);
        s_session.data_pcb = NULL;
        ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
        return;
    }

    /* Start listening */
    struct tcp_pcb *listen_pcb = tcp_listen(s_session.data_pcb);
    if (listen_pcb == NULL) {
        PRINTF("FTP: PASV tcp_listen failed\r\n");
        tcp_close(s_session.data_pcb);
        s_session.data_pcb = NULL;
        ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
        return;
    }
    s_session.data_pcb = listen_pcb;

    tcp_arg(s_session.data_pcb, NULL);
    tcp_accept(s_session.data_pcb, ftp_data_accept);

    /* Get our IP address from control connection */
    ip_addr_t *local_ip = &s_session.ctrl_pcb->local_ip;
    uint8_t *ip = (uint8_t *)&ip_2_ip4(local_ip)->addr;

    /* Send PASV response (matching original format) */
    char response[MAX_RESPONSE];
    snprintf(response, sizeof(response),
             "227 Entering Passive Mode (%d,%d,%d,%d,%d,%d)\r\n",
             ip[0], ip[1], ip[2], ip[3],
             s_pasv_port >> 8, s_pasv_port & 0xFF);
    ftp_send_multiline(s_session.ctrl_pcb, response);

    PRINTF("FTP: PASV mode - port %d\r\n", s_pasv_port);

    /* Increment PASV port for next time */
    s_pasv_port++;
    if (s_pasv_port > FTP_DATA_PORT_BASE + 100) {
        s_pasv_port = FTP_DATA_PORT_BASE;
    }

    s_session.transfer_mode = TRANSFER_MODE_PASV;
    s_session.state = FTP_STATE_PASV_LISTEN;
}

static void ftp_cmd_list(const char *arg, bool nlst)
{
    if (s_session.transfer_mode == TRANSFER_MODE_NONE) {
        ftp_send_response(s_session.ctrl_pcb, 425, "Use PORT or PASV first");
        return;
    }

    /* Determine directory to list */
    char list_path[FTP_MAX_PATH];
    if (strlen(arg) > 0 && arg[0] != '-') {
        ftp_build_path(list_path, sizeof(list_path), arg);
    } else {
        strcpy(list_path, s_session.current_dir);
    }

    /* Open directory */
    FRESULT fr = f_opendir(&s_session.dir, list_path);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Failed to open directory");
        return;
    }
    s_session.dir_open = true;
    s_session.nlst_mode = nlst;
    strcpy(s_session.transfer_path, list_path);

    if (s_session.transfer_mode == TRANSFER_MODE_PASV) {
        /* Wait for data connection in PASV mode */
        if (s_session.data_conn_pcb != NULL) {
            /* Already connected, start transfer */
            ftp_send_response(s_session.ctrl_pcb, 150, "Here comes the directory listing");
            s_session.state = FTP_STATE_TRANSFER_LIST;
            ftp_continue_list_transfer();
        } else {
            /* Wait for connection */
            s_session.state = FTP_STATE_TRANSFER_LIST;
        }
    } else {
        /* PORT mode - connect to client */
        s_session.data_conn_pcb = tcp_new();
        if (s_session.data_conn_pcb == NULL) {
            ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
            f_closedir(&s_session.dir);
            s_session.dir_open = false;
            return;
        }

        tcp_arg(s_session.data_conn_pcb, NULL);
        tcp_err(s_session.data_conn_pcb, ftp_data_err);

        err_t err = tcp_connect(s_session.data_conn_pcb, &s_session.data_ip,
                                s_session.data_port, ftp_data_connected);
        if (err != ERR_OK) {
            ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
            tcp_arg(s_session.data_conn_pcb, NULL);
            tcp_err(s_session.data_conn_pcb, NULL);
            tcp_close(s_session.data_conn_pcb);
            s_session.data_conn_pcb = NULL;
            f_closedir(&s_session.dir);
            s_session.dir_open = false;
            return;
        }

        s_session.state = FTP_STATE_DATA_CONNECTING;
    }
}

static void ftp_cmd_retr(const char *arg)
{
    if (s_session.transfer_mode == TRANSFER_MODE_NONE) {
        ftp_send_response(s_session.ctrl_pcb, 425, "Use PORT or PASV first");
        return;
    }

    char file_path[FTP_MAX_PATH];
    ftp_build_path(file_path, sizeof(file_path), arg);

    /* Open file for reading */
    FRESULT fr = f_open(&s_session.file, file_path, FA_READ);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Failed to open file");
        return;
    }
    s_session.file_open = true;
    s_session.transfer_offset = 0;
    s_session.transfer_start_us = Timer_GetUs();
    s_session.crc32 = 0xFFFFFFFF;
    strcpy(s_session.transfer_path, file_path);

    PRINTF("FTP: RETR %s (%u bytes)\r\n", arg, (unsigned)f_size(&s_session.file));

    if (s_session.transfer_mode == TRANSFER_MODE_PASV) {
        if (s_session.data_conn_pcb != NULL) {
            ftp_send_response(s_session.ctrl_pcb, 150, "Opening BINARY mode data connection for file transfer");
            s_session.state = FTP_STATE_TRANSFER_RETR;
            tcp_sent(s_session.data_conn_pcb, ftp_data_sent);
            ftp_continue_retr_transfer();
        } else {
            s_session.state = FTP_STATE_TRANSFER_RETR;
        }
    } else {
        /* PORT mode */
        s_session.data_conn_pcb = tcp_new();
        if (s_session.data_conn_pcb == NULL) {
            ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
            f_close(&s_session.file);
            s_session.file_open = false;
            return;
        }

        tcp_arg(s_session.data_conn_pcb, NULL);
        tcp_err(s_session.data_conn_pcb, ftp_data_err);

        err_t err = tcp_connect(s_session.data_conn_pcb, &s_session.data_ip,
                                s_session.data_port, ftp_data_connected);
        if (err != ERR_OK) {
            ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
            tcp_arg(s_session.data_conn_pcb, NULL);
            tcp_err(s_session.data_conn_pcb, NULL);
            tcp_close(s_session.data_conn_pcb);
            s_session.data_conn_pcb = NULL;
            f_close(&s_session.file);
            s_session.file_open = false;
            return;
        }

        s_session.state = FTP_STATE_DATA_CONNECTING;
    }
}

static void ftp_cmd_stor(const char *arg)
{
    if (s_session.transfer_mode == TRANSFER_MODE_NONE) {
        ftp_send_response(s_session.ctrl_pcb, 425, "Use PORT or PASV first");
        return;
    }

    char file_path[FTP_MAX_PATH];
    ftp_build_path(file_path, sizeof(file_path), arg);

    /* Open file for writing */
    FRESULT fr = f_open(&s_session.file, file_path, FA_WRITE | FA_CREATE_ALWAYS);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Failed to create file");
        return;
    }
    s_session.file_open = true;
    s_session.transfer_offset = 0;
    s_session.transfer_start_us = Timer_GetUs();
    s_session.crc32 = 0xFFFFFFFF;
    strcpy(s_session.transfer_path, file_path);

    PRINTF("FTP: STOR %s\r\n", arg);

    if (s_session.transfer_mode == TRANSFER_MODE_PASV) {
        if (s_session.data_conn_pcb != NULL) {
            ftp_send_response(s_session.ctrl_pcb, 150, "Opening BINARY mode data connection for file transfer");
            s_session.state = FTP_STATE_TRANSFER_STOR;
            tcp_recv(s_session.data_conn_pcb, ftp_data_recv);
        } else {
            s_session.state = FTP_STATE_TRANSFER_STOR;
        }
    } else {
        /* PORT mode */
        s_session.data_conn_pcb = tcp_new();
        if (s_session.data_conn_pcb == NULL) {
            ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
            f_close(&s_session.file);
            s_session.file_open = false;
            return;
        }

        tcp_arg(s_session.data_conn_pcb, NULL);
        tcp_err(s_session.data_conn_pcb, ftp_data_err);

        err_t err = tcp_connect(s_session.data_conn_pcb, &s_session.data_ip,
                                s_session.data_port, ftp_data_connected);
        if (err != ERR_OK) {
            ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
            tcp_arg(s_session.data_conn_pcb, NULL);
            tcp_err(s_session.data_conn_pcb, NULL);
            tcp_close(s_session.data_conn_pcb);
            s_session.data_conn_pcb = NULL;
            f_close(&s_session.file);
            s_session.file_open = false;
            return;
        }

        s_session.state = FTP_STATE_DATA_CONNECTING;
    }
}

static void ftp_cmd_dele(const char *arg)
{
    char file_path[FTP_MAX_PATH];
    ftp_build_path(file_path, sizeof(file_path), arg);

    FRESULT fr = f_unlink(file_path);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Delete operation failed");
    } else {
        ftp_send_response(s_session.ctrl_pcb, 250, "Delete operation successful");
    }
}

static void ftp_cmd_mkd(const char *arg)
{
    char dir_path[FTP_MAX_PATH];
    ftp_build_path(dir_path, sizeof(dir_path), arg);

    FRESULT fr = f_mkdir(dir_path);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Create directory operation failed");
    } else {
        ftp_send_response_fmt(s_session.ctrl_pcb, 257, "\"%s\" created", arg);
    }
}

static void ftp_cmd_rmd(const char *arg)
{
    char dir_path[FTP_MAX_PATH];
    ftp_build_path(dir_path, sizeof(dir_path), arg);

    FRESULT fr = f_unlink(dir_path);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Remove directory operation failed");
    } else {
        ftp_send_response(s_session.ctrl_pcb, 250, "Remove directory operation successful");
    }
}

static void ftp_cmd_size(const char *arg)
{
    char file_path[FTP_MAX_PATH];
    ftp_build_path(file_path, sizeof(file_path), arg);

    FILINFO fno;
    FRESULT fr = f_stat(file_path, &fno);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Could not get file size");
    } else {
        ftp_send_response_fmt(s_session.ctrl_pcb, 213, "%u", (unsigned)fno.fsize);
    }
}

static void ftp_cmd_xcrc(const char *arg)
{
    char file_path[FTP_MAX_PATH];
    ftp_build_path(file_path, sizeof(file_path), arg);

    FIL file;
    FRESULT fr = f_open(&file, file_path, FA_READ);
    if (fr != FR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 550, "Could not open file");
        return;
    }

    uint32_t crc = 0xFFFFFFFF;
    uint8_t buffer[512];
    UINT bytes_read;

    while ((fr = f_read(&file, buffer, sizeof(buffer), &bytes_read)) == FR_OK && bytes_read > 0) {
        crc = crc32_update(crc, buffer, bytes_read);
    }

    f_close(&file);
    crc ^= 0xFFFFFFFF;

    ftp_send_response_fmt(s_session.ctrl_pcb, 250, "%08X", (unsigned)crc);
}

static void ftp_cmd_xfmt(const char *arg)
{
    /* XFMT command: format SD card
     * Usage: XFMT [EXFAT|FAT32|AUTO] [label]
     */
    sdcard_format_t format = SDCARD_FORMAT_EXFAT;  /* Default to exFAT */
    const char *label = NULL;
    char format_arg[16] = {0};
    char label_arg[16] = {0};

    /* Parse arguments */
    if (arg && strlen(arg) > 0) {
        /* Try to parse format type and optional label */
        if (sscanf(arg, "%15s %15s", format_arg, label_arg) >= 1) {
            if (strcmp(format_arg, "EXFAT") == 0 || strcmp(format_arg, "exfat") == 0) {
                format = SDCARD_FORMAT_EXFAT;
            } else if (strcmp(format_arg, "FAT32") == 0 || strcmp(format_arg, "fat32") == 0) {
                format = SDCARD_FORMAT_FAT32;
            } else if (strcmp(format_arg, "AUTO") == 0 || strcmp(format_arg, "auto") == 0) {
                format = SDCARD_FORMAT_AUTO;
            } else {
                /* Treat as volume label if not a format type */
                strncpy(label_arg, format_arg, sizeof(label_arg) - 1);
                format = SDCARD_FORMAT_EXFAT;
            }
            if (strlen(label_arg) > 0) {
                label = label_arg;
            }
        }
    }

    PRINTF("FTP: XFMT - Formatting SD card as %s%s%s\r\n",
           format == SDCARD_FORMAT_EXFAT ? "exFAT" :
           format == SDCARD_FORMAT_FAT32 ? "FAT32" : "AUTO",
           label ? ", label=" : "",
           label ? label : "");

    /* Send intermediate response - formatting takes a while */
    ftp_send_response(s_session.ctrl_pcb, 150, "Formatting SD card, please wait...");

    /* Close any open data connections before format */
    ftp_close_data_connection();

    /* Perform format */
    if (SdCard_Format(format, label, NULL)) {
        /* Re-initialize FTP root directory after format */
        strcpy(s_session.current_dir, s_root_dir);

        ftp_send_response(s_session.ctrl_pcb, 250, "SD card formatted successfully");
    } else {
        ftp_send_response(s_session.ctrl_pcb, 550, "Format failed");
    }
}

static void ftp_cmd_xdmp(const char *arg)
{
    /* XDMP command: dump raw SD card sector(s)
     * Usage: XDMP <sector> [count]
     * Default count is 1
     */
    if (!SDManager_IsCardReady()) {
        ftp_send_response(s_session.ctrl_pcb, 550, "SD card not ready");
        return;
    }

    uint32_t sector = 0;
    uint32_t count = 1;

    /* Parse arguments */
    if (arg && strlen(arg) > 0) {
        int parsed = sscanf(arg, "%u %u", &sector, &count);
        if (parsed < 1) {
            ftp_send_response(s_session.ctrl_pcb, 501, "Usage: XDMP <sector> [count]");
            return;
        }
    } else {
        ftp_send_response(s_session.ctrl_pcb, 501, "Usage: XDMP <sector> [count]");
        return;
    }

    /* Limit count to avoid huge dumps */
    if (count > 16) count = 16;

    /* Buffer for one sector */
    AT_NONCACHEABLE_SECTION_ALIGN(static uint8_t sectorBuf[512], 32);

    PRINTF("FTP: XDMP sector %u, count %u\r\n", (unsigned)sector, (unsigned)count);

    /* Send multiline response with sector dump */
    char response[512];
    int len = snprintf(response, sizeof(response),
                       "211-Dumping %u sector(s) starting at %u\r\n",
                       (unsigned)count, (unsigned)sector);
    tcp_write(s_session.ctrl_pcb, response, len, TCP_WRITE_FLAG_COPY);

    for (uint32_t s = 0; s < count; s++) {
        uint32_t sect_num = sector + s;

        if (SD_ReadBlocks(&g_sd, sectorBuf, sect_num, 1) != kStatus_Success) {
            len = snprintf(response, sizeof(response),
                           "---Sector %u: READ FAILED\r\n", (unsigned)sect_num);
            tcp_write(s_session.ctrl_pcb, response, len, TCP_WRITE_FLAG_COPY);
            continue;
        }

        /* Header for this sector */
        len = snprintf(response, sizeof(response),
                       "---Sector %u:\r\n", (unsigned)sect_num);
        tcp_write(s_session.ctrl_pcb, response, len, TCP_WRITE_FLAG_COPY);

        /* Dump sector in hex, 16 bytes per line */
        for (int row = 0; row < 32; row++) {
            int offset = row * 16;
            len = snprintf(response, sizeof(response),
                           "%03X: %02X %02X %02X %02X %02X %02X %02X %02X  "
                           "%02X %02X %02X %02X %02X %02X %02X %02X  ",
                           offset,
                           sectorBuf[offset+0], sectorBuf[offset+1],
                           sectorBuf[offset+2], sectorBuf[offset+3],
                           sectorBuf[offset+4], sectorBuf[offset+5],
                           sectorBuf[offset+6], sectorBuf[offset+7],
                           sectorBuf[offset+8], sectorBuf[offset+9],
                           sectorBuf[offset+10], sectorBuf[offset+11],
                           sectorBuf[offset+12], sectorBuf[offset+13],
                           sectorBuf[offset+14], sectorBuf[offset+15]);

            /* Add ASCII representation */
            for (int i = 0; i < 16; i++) {
                uint8_t c = sectorBuf[offset + i];
                response[len++] = (c >= 0x20 && c < 0x7F) ? c : '.';
            }
            response[len++] = '\r';
            response[len++] = '\n';
            response[len] = '\0';

            tcp_write(s_session.ctrl_pcb, response, len, TCP_WRITE_FLAG_COPY);
        }

        /* Check signature at offset 510-511 */
        len = snprintf(response, sizeof(response),
                       "---Signature at 510-511: 0x%02X%02X\r\n",
                       sectorBuf[511], sectorBuf[510]);
        tcp_write(s_session.ctrl_pcb, response, len, TCP_WRITE_FLAG_COPY);

        /* For sector 0, parse MBR partition table */
        if (sect_num == 0) {
            len = snprintf(response, sizeof(response),
                           "---MBR Partition 1: Boot=%02X, Type=%02X, Start=%u, Size=%u sectors\r\n",
                           sectorBuf[446], sectorBuf[446+4],
                           (unsigned)(sectorBuf[446+8] | (sectorBuf[446+9]<<8) |
                                      (sectorBuf[446+10]<<16) | (sectorBuf[446+11]<<24)),
                           (unsigned)(sectorBuf[446+12] | (sectorBuf[446+13]<<8) |
                                      (sectorBuf[446+14]<<16) | (sectorBuf[446+15]<<24)));
            tcp_write(s_session.ctrl_pcb, response, len, TCP_WRITE_FLAG_COPY);
        }
    }

    tcp_write(s_session.ctrl_pcb, "211 End\r\n", 9, TCP_WRITE_FLAG_COPY);
    tcp_output(s_session.ctrl_pcb);
}

static void ftp_cmd_quit(void)
{
    ftp_send_response(s_session.ctrl_pcb, 221, "Goodbye");
    ftp_close_client();
}

/*******************************************************************************
 * Command Processing
 ******************************************************************************/

static void ftp_process_command(const char *command, const char *arg)
{
    PRINTF("FTP: <- %s %s\r\n", command, arg);

    /* Commands available before login */
    if (strcmp(command, "USER") == 0) {
        ftp_cmd_user(arg);
    } else if (strcmp(command, "PASS") == 0) {
        ftp_cmd_pass(arg);
    } else if (strcmp(command, "QUIT") == 0) {
        ftp_cmd_quit();
    } else if (s_session.state < FTP_STATE_LOGGED_IN) {
        ftp_send_response(s_session.ctrl_pcb, 530, "Please login with USER and PASS");
    }
    /* Commands available after login */
    else if (strcmp(command, "SYST") == 0) {
        ftp_cmd_syst();
    } else if (strcmp(command, "FEAT") == 0) {
        ftp_cmd_feat();
    } else if (strcmp(command, "OPTS") == 0) {
        ftp_cmd_opts(arg);
    } else if (strcmp(command, "PWD") == 0 || strcmp(command, "XPWD") == 0) {
        ftp_cmd_pwd();
    } else if (strcmp(command, "CWD") == 0 || strcmp(command, "XCWD") == 0) {
        ftp_cmd_cwd(arg);
    } else if (strcmp(command, "CDUP") == 0 || strcmp(command, "XCUP") == 0) {
        ftp_cmd_cdup();
    } else if (strcmp(command, "TYPE") == 0) {
        ftp_cmd_type(arg);
    } else if (strcmp(command, "PORT") == 0) {
        ftp_cmd_port(arg);
    } else if (strcmp(command, "PASV") == 0) {
        ftp_cmd_pasv();
    } else if (strcmp(command, "LIST") == 0) {
        ftp_cmd_list(arg, false);
    } else if (strcmp(command, "NLST") == 0) {
        ftp_cmd_list(arg, true);
    } else if (strcmp(command, "RETR") == 0) {
        ftp_cmd_retr(arg);
    } else if (strcmp(command, "STOR") == 0) {
        ftp_cmd_stor(arg);
    } else if (strcmp(command, "DELE") == 0) {
        ftp_cmd_dele(arg);
    } else if (strcmp(command, "MKD") == 0 || strcmp(command, "XMKD") == 0) {
        ftp_cmd_mkd(arg);
    } else if (strcmp(command, "RMD") == 0 || strcmp(command, "XRMD") == 0) {
        ftp_cmd_rmd(arg);
    } else if (strcmp(command, "SIZE") == 0) {
        ftp_cmd_size(arg);
    } else if (strcmp(command, "XCRC") == 0) {
        ftp_cmd_xcrc(arg);
    } else if (strcmp(command, "XFMT") == 0) {
        ftp_cmd_xfmt(arg);
    } else if (strcmp(command, "XDMP") == 0) {
        ftp_cmd_xdmp(arg);
    } else if (strcmp(command, "NOOP") == 0) {
        ftp_send_response(s_session.ctrl_pcb, 200, "NOOP ok");
    } else {
        ftp_send_response(s_session.ctrl_pcb, 502, "Command not implemented");
    }
}

/*******************************************************************************
 * Data Transfer Continuations
 ******************************************************************************/

static void ftp_continue_list_transfer(void)
{
    if (s_session.data_conn_pcb == NULL || !s_session.dir_open) {
        return;
    }

    /* Check if we can send more data */
    u16_t send_len = tcp_sndbuf(s_session.data_conn_pcb);
    if (send_len < 256) {
        return;  /* Wait for more buffer space */
    }

    FILINFO fno;
    FRESULT fr;
    char line[512];
    int lines_sent = 0;

    while ((fr = f_readdir(&s_session.dir, &fno)) == FR_OK && fno.fname[0] != '\0') {
        if (s_session.nlst_mode) {
            /* NLST: just filename */
            snprintf(line, sizeof(line), "%s\r\n", fno.fname);
        } else {
            /* LIST: ls -l format (matching original) */
            char perms[11];
            perms[0] = (fno.fattrib & AM_DIR) ? 'd' : '-';
            perms[1] = 'r';
            perms[2] = (fno.fattrib & AM_RDO) ? '-' : 'w';
            perms[3] = (fno.fattrib & AM_DIR) ? 'x' : '-';
            perms[4] = 'r';
            perms[5] = '-';
            perms[6] = (fno.fattrib & AM_DIR) ? 'x' : '-';
            perms[7] = 'r';
            perms[8] = '-';
            perms[9] = (fno.fattrib & AM_DIR) ? 'x' : '-';
            perms[10] = '\0';

            /* Date/time formatting */
            char date_str[20];
            snprintf(date_str, sizeof(date_str), "%s %2d %02d:%02d",
                    "Jan", /* Simplified - FatFS doesn't give us month name easily */
                    (fno.fdate & 0x1F),
                    (fno.ftime >> 11) & 0x1F,
                    (fno.ftime >> 5) & 0x3F);

            snprintf(line, sizeof(line), "%s %3d %-8s %-8s %8lu %s %s\r\n",
                    perms, 1, "ftp", "ftp",
                    (unsigned long)fno.fsize, date_str, fno.fname);
        }

        size_t len = strlen(line);
        if (tcp_sndbuf(s_session.data_conn_pcb) < len) {
            /* Out of buffer, we'll continue later */
            break;
        }

        tcp_write(s_session.data_conn_pcb, line, len, TCP_WRITE_FLAG_COPY);
        lines_sent++;

        if (lines_sent >= 10) {
            /* Send what we have and continue later */
            tcp_output(s_session.data_conn_pcb);
            return;
        }
    }

    /* End of directory */
    if (fno.fname[0] == '\0') {
        tcp_output(s_session.data_conn_pcb);

        /* Clear callbacks and abort connection for immediate cleanup.
         * Using tcp_abort instead of tcp_close to avoid lwIP crash during
         * close handshake with PCB state corruption. */
        tcp_arg(s_session.data_conn_pcb, NULL);
        tcp_recv(s_session.data_conn_pcb, NULL);
        tcp_err(s_session.data_conn_pcb, NULL);
        tcp_sent(s_session.data_conn_pcb, NULL);
        tcp_abort(s_session.data_conn_pcb);
        s_session.data_conn_pcb = NULL;

        f_closedir(&s_session.dir);
        s_session.dir_open = false;

        ftp_send_response(s_session.ctrl_pcb, 226, "Directory send OK");
        s_session.state = FTP_STATE_LOGGED_IN;
        s_session.transfer_mode = TRANSFER_MODE_NONE;  /* Reset for next transfer */
    }
}

static void ftp_continue_retr_transfer(void)
{
    if (s_session.data_conn_pcb == NULL || !s_session.file_open) {
        return;
    }

    /* Check how much we can send */
    u16_t send_len = tcp_sndbuf(s_session.data_conn_pcb);
    if (send_len < 256) {
        return;  /* Wait for more buffer space */
    }

    if (send_len > DATA_CHUNK_SIZE) {
        send_len = DATA_CHUNK_SIZE;
    }

    static uint8_t buffer[DATA_CHUNK_SIZE];  /* Static to avoid stack overflow in callbacks */
    UINT bytes_read;

    FRESULT fr = f_read(&s_session.file, buffer, send_len, &bytes_read);
    if (fr != FR_OK || bytes_read == 0) {
        /* End of file or error */
        tcp_output(s_session.data_conn_pcb);
        /* Clear callbacks and abort connection for immediate cleanup */
        tcp_arg(s_session.data_conn_pcb, NULL);
        tcp_recv(s_session.data_conn_pcb, NULL);
        tcp_err(s_session.data_conn_pcb, NULL);
        tcp_sent(s_session.data_conn_pcb, NULL);
        tcp_abort(s_session.data_conn_pcb);
        s_session.data_conn_pcb = NULL;

        s_session.crc32 ^= 0xFFFFFFFF;
        s_session.stats.current_crc32 = s_session.crc32;
        s_session.stats.bytes_sent += s_session.transfer_offset;
        s_session.stats.files_sent++;

        f_close(&s_session.file);
        s_session.file_open = false;

        /* Calculate and display transfer speed */
        uint32_t elapsed_us = Timer_GetUs() - s_session.transfer_start_us;
        char speed_buf[32];
        ftp_format_speed(s_session.transfer_offset, elapsed_us, speed_buf, sizeof(speed_buf));
        PRINTF("FTP: RETR complete - %u bytes, CRC32=%08X, %s\r\n",
               (unsigned)s_session.transfer_offset,
               (unsigned)s_session.stats.current_crc32,
               speed_buf);

        ftp_send_response(s_session.ctrl_pcb, 226, "Transfer complete");
        s_session.state = FTP_STATE_LOGGED_IN;
        s_session.transfer_mode = TRANSFER_MODE_NONE;  /* Reset for next transfer */
        return;
    }

    /* Update CRC */
    s_session.crc32 = crc32_update(s_session.crc32, buffer, bytes_read);
    s_session.transfer_offset += bytes_read;

    /* Send data */
    tcp_write(s_session.data_conn_pcb, buffer, bytes_read, TCP_WRITE_FLAG_COPY);
    tcp_output(s_session.data_conn_pcb);
}

/*******************************************************************************
 * lwIP Callbacks - Control Connection
 ******************************************************************************/

static err_t ftp_ctrl_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;

    if (err != ERR_OK || newpcb == NULL) {
        return ERR_VAL;
    }

    /* Only allow one client at a time */
    if (s_session.ctrl_pcb != NULL) {
        tcp_abort(newpcb);
        return ERR_ABRT;
    }

    PRINTF("FTP: Client connected from %d.%d.%d.%d\r\n",
           ip4_addr1(&newpcb->remote_ip), ip4_addr2(&newpcb->remote_ip),
           ip4_addr3(&newpcb->remote_ip), ip4_addr4(&newpcb->remote_ip));

    s_session.ctrl_pcb = newpcb;
    s_session.state = FTP_STATE_CONNECTED;
    strcpy(s_session.current_dir, s_root_dir);

    tcp_arg(newpcb, NULL);
    tcp_recv(newpcb, ftp_ctrl_recv);
    tcp_err(newpcb, ftp_ctrl_err);
    tcp_nagle_disable(newpcb);

    /* Send welcome message */
    ftp_send_response(newpcb, 220, "RT1060 FTP Server ready");

    return ERR_OK;
}

static err_t ftp_ctrl_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    (void)arg;
    (void)tpcb;

    if (err != ERR_OK || p == NULL) {
        if (p != NULL) {
            pbuf_free(p);
        }
        /* If err != ERR_OK, the PCB may already be freed by lwIP.
         * Set ctrl_pcb to NULL to prevent ftp_close_client from trying to close it. */
        if (err != ERR_OK) {
            s_session.ctrl_pcb = NULL;
        }
        ftp_close_client();
        return ERR_OK;
    }

    /* Append to command buffer */
    struct pbuf *q = p;
    while (q != NULL) {
        size_t copy_len = q->len;
        if (s_session.cmd_len + copy_len >= FTP_CMD_BUFFER_SIZE - 1) {
            copy_len = FTP_CMD_BUFFER_SIZE - 1 - s_session.cmd_len;
        }

        memcpy(s_session.cmd_buffer + s_session.cmd_len, q->payload, copy_len);
        s_session.cmd_len += copy_len;
        q = q->next;
    }
    s_session.cmd_buffer[s_session.cmd_len] = '\0';

    tcp_recved(tpcb, p->tot_len);
    pbuf_free(p);

    /* Process complete commands (ending with \r\n) */
    char *line_end;
    while ((line_end = strstr(s_session.cmd_buffer, "\r\n")) != NULL) {
        *line_end = '\0';

        /* Parse command and argument */
        char *cmd = s_session.cmd_buffer;
        char *arg = strchr(cmd, ' ');

        if (arg != NULL) {
            *arg = '\0';
            arg++;
            /* Trim leading spaces from argument */
            while (*arg == ' ') arg++;
        } else {
            arg = "";
        }

        /* Convert command to uppercase */
        for (char *c = cmd; *c; c++) {
            if (*c >= 'a' && *c <= 'z') {
                *c -= 32;
            }
        }

        /* Process command */
        ftp_process_command(cmd, arg);

        /* Check if connection was closed (e.g., by QUIT command) */
        if (s_session.ctrl_pcb == NULL) {
            return ERR_CLSD;
        }

        /* Remove processed command from buffer */
        size_t processed = (line_end + 2) - s_session.cmd_buffer;
        s_session.cmd_len -= processed;
        memmove(s_session.cmd_buffer, line_end + 2, s_session.cmd_len + 1);
    }

    return ERR_OK;
}

static void ftp_ctrl_err(void *arg, err_t err)
{
    (void)arg;
    (void)err;

    PRINTF("FTP: Control connection error\r\n");

    s_session.ctrl_pcb = NULL;  /* PCB already freed by lwIP */
    ftp_close_data_connection();
    memset(&s_session, 0, sizeof(s_session));
    s_session.state = FTP_STATE_IDLE;
    strcpy(s_session.current_dir, s_root_dir);
}

/*******************************************************************************
 * lwIP Callbacks - Data Connection
 ******************************************************************************/

static err_t ftp_data_accept(void *arg, struct tcp_pcb *newpcb, err_t err)
{
    (void)arg;

    if (err != ERR_OK || newpcb == NULL) {
        return ERR_VAL;
    }

    PRINTF("FTP: Data connection accepted\r\n");

    s_session.data_conn_pcb = newpcb;

    tcp_arg(newpcb, NULL);
    tcp_err(newpcb, ftp_data_err);
    tcp_nagle_disable(newpcb);

    /* Close the listening PCB - clear callbacks before closing */
    if (s_session.data_pcb != NULL) {
        tcp_arg(s_session.data_pcb, NULL);
        tcp_accept(s_session.data_pcb, NULL);
        tcp_close(s_session.data_pcb);
        s_session.data_pcb = NULL;
    }

    /* Start transfer based on pending state */
    if (s_session.state == FTP_STATE_TRANSFER_LIST) {
        ftp_send_response(s_session.ctrl_pcb, 150, "Here comes the directory listing");
        tcp_sent(newpcb, ftp_data_sent);  /* Need callback to continue sending after buffer drains */
        ftp_continue_list_transfer();
    } else if (s_session.state == FTP_STATE_TRANSFER_RETR) {
        ftp_send_response(s_session.ctrl_pcb, 150, "Opening BINARY mode data connection for file transfer");
        tcp_sent(newpcb, ftp_data_sent);
        ftp_continue_retr_transfer();
    } else if (s_session.state == FTP_STATE_TRANSFER_STOR) {
        ftp_send_response(s_session.ctrl_pcb, 150, "Opening BINARY mode data connection for file transfer");
        tcp_recv(newpcb, ftp_data_recv);
    }

    return ERR_OK;
}

static err_t ftp_data_connected(void *arg, struct tcp_pcb *tpcb, err_t err)
{
    (void)arg;

    if (err != ERR_OK) {
        ftp_send_response(s_session.ctrl_pcb, 425, "Cannot open data connection");
        ftp_close_data_connection();
        s_session.state = FTP_STATE_LOGGED_IN;
        return ERR_OK;
    }

    PRINTF("FTP: Data connection established (PORT mode)\r\n");

    tcp_nagle_disable(tpcb);

    /* Start transfer based on pending state */
    if (s_session.state == FTP_STATE_DATA_CONNECTING) {
        if (s_session.dir_open) {
            ftp_send_response(s_session.ctrl_pcb, 150, "Here comes the directory listing");
            s_session.state = FTP_STATE_TRANSFER_LIST;
            ftp_continue_list_transfer();
        } else if (s_session.file_open) {
            ftp_send_response(s_session.ctrl_pcb, 150, "Opening BINARY mode data connection for file transfer");
            /* Determine if RETR or STOR based on file mode - for STOR we set recv callback */
            FRESULT fr = f_lseek(&s_session.file, 0);
            if (f_tell(&s_session.file) == 0 && f_size(&s_session.file) == 0) {
                /* File is empty and at start - likely STOR */
                s_session.state = FTP_STATE_TRANSFER_STOR;
                tcp_recv(tpcb, ftp_data_recv);
            } else {
                s_session.state = FTP_STATE_TRANSFER_RETR;
                tcp_sent(tpcb, ftp_data_sent);
                ftp_continue_retr_transfer();
            }
        }
    }

    return ERR_OK;
}

static err_t ftp_data_recv(void *arg, struct tcp_pcb *tpcb, struct pbuf *p, err_t err)
{
    (void)arg;

    if (err != ERR_OK || p == NULL) {
        /* Connection closed or error - end of transfer */
        if (p != NULL) {
            pbuf_free(p);
        }

        if (s_session.file_open) {
            s_session.crc32 ^= 0xFFFFFFFF;
            s_session.stats.current_crc32 = s_session.crc32;
            s_session.stats.bytes_received += s_session.transfer_offset;
            s_session.stats.files_received++;

            f_close(&s_session.file);
            s_session.file_open = false;

            /* Calculate and display transfer speed */
            uint32_t elapsed_us = Timer_GetUs() - s_session.transfer_start_us;
            char speed_buf[32];
            ftp_format_speed(s_session.transfer_offset, elapsed_us, speed_buf, sizeof(speed_buf));
            PRINTF("FTP: STOR complete - %u bytes, CRC32=%08X, %s\r\n",
                   (unsigned)s_session.transfer_offset,
                   (unsigned)s_session.stats.current_crc32,
                   speed_buf);

            ftp_send_response(s_session.ctrl_pcb, 226, "Transfer complete");
        }

        /* Only close the PCB if err == ERR_OK (graceful close).
         * If err != ERR_OK, lwIP may have already freed the PCB. */
        if (err == ERR_OK && tpcb != NULL) {
            tcp_arg(tpcb, NULL);
            tcp_recv(tpcb, NULL);
            tcp_err(tpcb, NULL);
            tcp_sent(tpcb, NULL);
            /* Use tcp_abort for immediate cleanup */
            tcp_abort(tpcb);
        }
        s_session.data_conn_pcb = NULL;
        s_session.state = FTP_STATE_LOGGED_IN;
        s_session.transfer_mode = TRANSFER_MODE_NONE;  /* Reset for next transfer */

        return ERR_OK;
    }

    /* Write received data to file */
    struct pbuf *q = p;
    while (q != NULL) {
        UINT bytes_written;
        FRESULT fr = f_write(&s_session.file, q->payload, q->len, &bytes_written);

        if (fr != FR_OK || bytes_written != q->len) {
            PRINTF("FTP: Write error\r\n");
            pbuf_free(p);
            ftp_send_response(s_session.ctrl_pcb, 451, "Write error");
            ftp_close_data_connection();
            s_session.state = FTP_STATE_LOGGED_IN;
            return ERR_ABRT;
        }

        s_session.crc32 = crc32_update(s_session.crc32, q->payload, q->len);
        s_session.transfer_offset += q->len;

        q = q->next;
    }

    tcp_recved(tpcb, p->tot_len);
    pbuf_free(p);

    return ERR_OK;
}

static err_t ftp_data_sent(void *arg, struct tcp_pcb *tpcb, u16_t len)
{
    (void)arg;
    (void)len;

    /* Verify the PCB is still valid */
    if (tpcb != s_session.data_conn_pcb || s_session.data_conn_pcb == NULL) {
        /* Stale callback after connection closed - ignore */
        return ERR_OK;
    }

    /* Continue sending file data */
    if (s_session.state == FTP_STATE_TRANSFER_RETR) {
        ftp_continue_retr_transfer();
    } else if (s_session.state == FTP_STATE_TRANSFER_LIST) {
        ftp_continue_list_transfer();
    }

    return ERR_OK;
}

static void ftp_data_err(void *arg, err_t err)
{
    (void)arg;
    (void)err;

    PRINTF("FTP: Data connection error\r\n");

    s_session.data_conn_pcb = NULL;  /* PCB already freed by lwIP */

    if (s_session.file_open) {
        f_close(&s_session.file);
        s_session.file_open = false;
    }

    if (s_session.dir_open) {
        f_closedir(&s_session.dir);
        s_session.dir_open = false;
    }

    /* Only send response if control connection is still valid */
    if (s_session.ctrl_pcb != NULL) {
        ftp_send_response(s_session.ctrl_pcb, 426, "Connection closed; transfer aborted");
    }
    s_session.state = FTP_STATE_LOGGED_IN;
    s_session.transfer_mode = TRANSFER_MODE_NONE;  /* Reset for next transfer */
}

/*******************************************************************************
 * Public API
 ******************************************************************************/

bool FtpServer_Init(void)
{
    if (s_initialized) {
        return true;
    }

    PRINTF("FTP Server: Initializing...\r\n");

    /* Build CRC32 table */
    crc32_build_table();

    /* Initialize session */
    memset(&s_session, 0, sizeof(s_session));
    s_session.state = FTP_STATE_IDLE;
    strcpy(s_session.current_dir, s_root_dir);

    /* Create listening PCB */
    s_listen_pcb = tcp_new();
    if (s_listen_pcb == NULL) {
        PRINTF("FTP Server: Failed to create PCB\r\n");
        return false;
    }

    err_t err = tcp_bind(s_listen_pcb, IP_ADDR_ANY, FTP_CONTROL_PORT);
    if (err != ERR_OK) {
        PRINTF("FTP Server: Failed to bind to port %d\r\n", FTP_CONTROL_PORT);
        tcp_close(s_listen_pcb);
        s_listen_pcb = NULL;
        return false;
    }

    struct tcp_pcb *listen_pcb = tcp_listen(s_listen_pcb);
    if (listen_pcb == NULL) {
        PRINTF("FTP Server: Failed to listen\r\n");
        tcp_close(s_listen_pcb);
        s_listen_pcb = NULL;
        return false;
    }
    s_listen_pcb = listen_pcb;

    tcp_accept(s_listen_pcb, ftp_ctrl_accept);

    s_initialized = true;
    PRINTF("FTP Server: Ready on port %d\r\n", FTP_CONTROL_PORT);

    return true;
}

void FtpServer_Task(void)
{
    /* Nothing to do - all handled by lwIP callbacks */
}

bool FtpServer_IsInitialized(void)
{
    return s_initialized;
}

bool FtpServer_IsConnected(void)
{
    return s_session.ctrl_pcb != NULL;
}

ftp_state_t FtpServer_GetState(void)
{
    return s_session.state;
}

bool FtpServer_GetStats(ftp_stats_t *stats)
{
    if (stats == NULL) {
        return false;
    }

    memcpy(stats, &s_session.stats, sizeof(ftp_stats_t));
    return true;
}

void FtpServer_SetRootDir(const char *path)
{
    if (path != NULL) {
        strncpy(s_root_dir, path, FTP_MAX_PATH - 1);
        s_root_dir[FTP_MAX_PATH - 1] = '\0';

        /* Update current directory if not in a session */
        if (s_session.ctrl_pcb == NULL) {
            strcpy(s_session.current_dir, s_root_dir);
        }
    }
}

void FtpServer_PrintStatus(void)
{
    PRINTF("FTP Server Status:\r\n");
    PRINTF("  Initialized: %s\r\n", s_initialized ? "Yes" : "No");
    PRINTF("  Connected: %s\r\n", s_session.ctrl_pcb != NULL ? "Yes" : "No");
    PRINTF("  State: %d\r\n", s_session.state);
    PRINTF("  Root directory: %s\r\n", s_root_dir);
    PRINTF("  Current directory: %s\r\n", s_session.current_dir);
    PRINTF("  Files sent: %u\r\n", (unsigned)s_session.stats.files_sent);
    PRINTF("  Files received: %u\r\n", (unsigned)s_session.stats.files_received);
    PRINTF("  Bytes sent: %u\r\n", (unsigned)s_session.stats.bytes_sent);
    PRINTF("  Bytes received: %u\r\n", (unsigned)s_session.stats.bytes_received);
}
