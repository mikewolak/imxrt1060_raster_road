/*
 * FTP Server for lwIP + FatFS on i.MX RT1060-EVK
 * Port of github.com/mikewolak/ftpserver to lwIP raw API
 *
 * Supports (1:1 with original):
 * - USER/PASS login (anonymous)
 * - SYST/FEAT/OPTS system info
 * - PWD/CWD/CDUP directory navigation
 * - TYPE transfer type (ASCII/Binary)
 * - PORT active mode data connections
 * - PASV passive mode data connections
 * - LIST/NLST directory listing
 * - RETR file download
 * - STOR file upload
 * - DELE file delete
 * - MKD/RMD directory create/remove
 * - SIZE file size query
 * - QUIT disconnect
 * - XCRC CRC32 verification (extension)
 */

#ifndef FTP_SERVER_H
#define FTP_SERVER_H

#include <stdint.h>
#include <stdbool.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* FTP port numbers */
#define FTP_CONTROL_PORT        21
#define FTP_DATA_PORT_BASE      50000   /* PASV ports start here */

/* Buffer sizes */
#define FTP_MAX_PATH            256
#define FTP_CMD_BUFFER_SIZE     512
#define FTP_DATA_BUFFER_SIZE    4096

/* Transfer modes (matching original) */
#define TRANSFER_MODE_NONE      0
#define TRANSFER_MODE_PORT      1
#define TRANSFER_MODE_PASV      2

/* FTP session state */
typedef enum {
    FTP_STATE_IDLE,             /* No client connected */
    FTP_STATE_CONNECTED,        /* Control connection established */
    FTP_STATE_USER_OK,          /* USER command received */
    FTP_STATE_LOGGED_IN,        /* Authenticated */
    FTP_STATE_PASV_LISTEN,      /* PASV mode, listening for data connection */
    FTP_STATE_DATA_CONNECTING,  /* PORT mode, connecting to client */
    FTP_STATE_DATA_CONNECTED,   /* Data connection established */
    FTP_STATE_TRANSFER_LIST,    /* Sending directory listing */
    FTP_STATE_TRANSFER_RETR,    /* Sending file */
    FTP_STATE_TRANSFER_STOR,    /* Receiving file */
    FTP_STATE_CLOSING           /* Connection closing */
} ftp_state_t;

/* Transfer statistics */
typedef struct {
    uint32_t bytes_received;
    uint32_t bytes_sent;
    uint32_t files_received;
    uint32_t files_sent;
    uint32_t current_crc32;     /* CRC32 of current/last transfer */
} ftp_stats_t;

/*******************************************************************************
 * API Functions
 ******************************************************************************/

/**
 * @brief Initialize the FTP server
 * @return true on success, false on failure
 */
bool FtpServer_Init(void);

/**
 * @brief Periodic task - call from main loop
 * Handles ongoing data transfers
 */
void FtpServer_Task(void);

/**
 * @brief Check if FTP server is initialized
 * @return true if initialized
 */
bool FtpServer_IsInitialized(void);

/**
 * @brief Check if a client is connected
 * @return true if client connected
 */
bool FtpServer_IsConnected(void);

/**
 * @brief Get current session state
 * @return Current FTP state
 */
ftp_state_t FtpServer_GetState(void);

/**
 * @brief Get transfer statistics
 * @param stats Pointer to stats structure to fill
 * @return true on success
 */
bool FtpServer_GetStats(ftp_stats_t *stats);

/**
 * @brief Set the root directory for FTP access
 * @param path Root directory path (e.g., "/" or "/doom")
 */
void FtpServer_SetRootDir(const char *path);

/**
 * @brief Print FTP server status to console
 */
void FtpServer_PrintStatus(void);

#endif /* FTP_SERVER_H */
