/*
 * TCP/IP Performance Test - Protocol Header
 * Shared between board and Linux client
 */

#ifndef TCP_TEST_H
#define TCP_TEST_H

#include <stdint.h>

/* Test server port */
#define TCP_TEST_PORT           7777

/* Protocol commands (client -> board) */
#define TCP_CMD_START           0x01    /* Start test: [cmd][total_size:4][block_size:4] */
#define TCP_CMD_DATA            0x02    /* Data block: [cmd][block_len:4][data...] */
#define TCP_CMD_END             0x03    /* End test, request CRC */
#define TCP_CMD_ABORT           0xFF    /* Abort test */

/* Protocol responses (board -> client) */
#define TCP_RSP_ACK             0x00    /* Acknowledged */
#define TCP_RSP_CRC             0x01    /* CRC result: [rsp][crc32:4][time_ms:4] */
#define TCP_RSP_ERROR           0xFF    /* Error: [rsp][error_code:1] */

/* Error codes */
#define TCP_ERR_NONE            0x00
#define TCP_ERR_SIZE_TOO_LARGE  0x01
#define TCP_ERR_OUT_OF_MEMORY   0x02
#define TCP_ERR_TIMEOUT         0x03
#define TCP_ERR_PROTOCOL        0x04
#define TCP_ERR_ABORTED         0x05

/* Limits */
#define TCP_TEST_MAX_SIZE       (16 * 1024 * 1024)  /* 16MB max */
#define TCP_TEST_MIN_BLOCK      64
#define TCP_TEST_MAX_BLOCK      (64 * 1024)         /* 64KB max block */
#define TCP_TEST_TIMEOUT_MS     10000               /* 10 second timeout */

/* Packet header structure (for reference) */
#pragma pack(push, 1)
typedef struct {
    uint8_t cmd;
    uint32_t total_size;
    uint32_t block_size;
} tcp_test_start_t;

typedef struct {
    uint8_t cmd;
    uint32_t block_len;
    /* followed by data */
} tcp_test_data_hdr_t;

typedef struct {
    uint8_t rsp;
    uint32_t crc32;
    uint32_t time_ms;
} tcp_test_crc_result_t;
#pragma pack(pop)

#include <stdbool.h>

/* Board-side API (only used on firmware) */
bool TcpTest_Init(void);
void TcpTest_Task(void);
bool TcpTest_IsConnected(void);
void TcpTest_GetStats(uint32_t *received, uint32_t *total);

#endif /* TCP_TEST_H */
