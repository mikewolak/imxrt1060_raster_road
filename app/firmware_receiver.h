/*
 * Firmware Receiver - TCP server for receiving firmware over network
 *
 * Protocol:
 *   1. Client connects to port 5555
 *   2. Client sends firmware header (32 bytes)
 *   3. Server responds with ACK (4 bytes: "ACK\0" or "NAK\0")
 *   4. Client sends firmware data in chunks
 *   5. After all data received, server verifies CRC32
 *   6. Server writes boot image to SD card
 *   7. Server responds with final status
 */

#ifndef _FIRMWARE_RECEIVER_H_
#define _FIRMWARE_RECEIVER_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* TCP port for firmware receiver */
#define FIRMWARE_RECEIVER_PORT      5555

/* Receive buffer size in SDRAM */
#define FIRMWARE_BUFFER_SIZE        (16 * 1024 * 1024)  /* 16 MB in SDRAM */
#define FIRMWARE_BUFFER_ADDR        0x80000000          /* SDRAM base address */

/* Protocol responses */
#define FW_RESP_ACK                 "ACK"
#define FW_RESP_NAK                 "NAK"
#define FW_RESP_OK                  "OK!"
#define FW_RESP_ERR                 "ERR"

/* Receiver state */
typedef enum {
    kFwRecv_Idle = 0,           /* Waiting for connection */
    kFwRecv_WaitingHeader,      /* Connected, waiting for header */
    kFwRecv_ReceivingData,      /* Receiving firmware data */
    kFwRecv_Verifying,          /* Verifying CRC32 */
    kFwRecv_Writing,            /* Writing to SD card */
    kFwRecv_Complete,           /* Transfer complete */
    kFwRecv_Error,              /* Error occurred */
} firmware_receiver_state_t;

/* Transfer statistics */
typedef struct {
    uint32_t bytesReceived;     /* Bytes received so far */
    uint32_t totalSize;         /* Total firmware size */
    uint32_t startTimeMs;       /* Transfer start time */
    uint32_t elapsedMs;         /* Elapsed time */
    firmware_receiver_state_t state;
} firmware_receiver_stats_t;

/*!
 * @brief Initialize the firmware receiver
 * @return true if successful
 */
bool FirmwareReceiver_Init(void);

/*!
 * @brief Task function - must be called periodically from main loop
 * Handles TCP connections and data reception
 */
void FirmwareReceiver_Task(void);

/*!
 * @brief Get current receiver state
 * @return Current state
 */
firmware_receiver_state_t FirmwareReceiver_GetState(void);

/*!
 * @brief Get transfer statistics
 * @param stats Pointer to stats structure to fill
 */
void FirmwareReceiver_GetStats(firmware_receiver_stats_t *stats);

/*!
 * @brief Check if a transfer is in progress
 * @return true if transfer is active
 */
bool FirmwareReceiver_IsBusy(void);

/*!
 * @brief Abort any ongoing transfer
 */
void FirmwareReceiver_Abort(void);

#ifdef __cplusplus
}
#endif

#endif /* _FIRMWARE_RECEIVER_H_ */
