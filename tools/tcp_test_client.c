/*
 * TCP/IP Performance Test Client for Linux
 * Sends data to MIMXRT1060-EVK, receives CRC32 verification
 *
 * Build: gcc -std=c99 -O2 -o tcp_test_client tcp_test_client.c
 */

#define _GNU_SOURCE
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <getopt.h>
#include <errno.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>

/* Protocol constants - must match tcp_test.h on board */
#define TCP_TEST_PORT           7777
#define TCP_CMD_START           0x01
#define TCP_CMD_DATA            0x02
#define TCP_CMD_END             0x03
#define TCP_CMD_ABORT           0xFF

#define TCP_RSP_ACK             0x00
#define TCP_RSP_CRC             0x01
#define TCP_RSP_ERROR           0xFF

#define TCP_ERR_SIZE_TOO_LARGE  0x01
#define TCP_ERR_OUT_OF_MEMORY   0x02
#define TCP_ERR_TIMEOUT         0x03
#define TCP_ERR_PROTOCOL        0x04
#define TCP_ERR_ABORTED         0x05

#define TCP_TEST_MAX_SIZE       (16 * 1024 * 1024)
#define TCP_TEST_TIMEOUT_MS     10000

/* CRC32 PKZIP polynomial */
#define CRC32_POLYNOMIAL        0xEDB88320U

/* Global state for signal handler */
static volatile sig_atomic_t g_abort_requested = 0;
static int g_sock = -1;

/* CRC32 table */
static uint32_t crc32_table[256];

/*******************************************************************************
 * CRC32 Implementation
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
        crc32_table[i] = crc;
    }
}

static uint32_t crc32_calc(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFF;
    while (len--)
    {
        crc = (crc >> 8) ^ crc32_table[(crc ^ *data++) & 0xFF];
    }
    return crc ^ 0xFFFFFFFF;
}

/*******************************************************************************
 * Signal Handler
 ******************************************************************************/

static void signal_handler(int sig)
{
    (void)sig;
    g_abort_requested = 1;
}

static void setup_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

/*******************************************************************************
 * Socket Helpers
 ******************************************************************************/

static int set_socket_timeout(int sock, int recv_timeout_ms)
{
    struct timeval tv;
    tv.tv_sec = recv_timeout_ms / 1000;
    tv.tv_usec = (recv_timeout_ms % 1000) * 1000;

    /* Only set receive timeout - send should block for TCP flow control */
    if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0)
        return -1;

    /* No send timeout - let TCP flow control work */
    return 0;
}

static int connect_with_timeout(const char *host, int port, int timeout_ms)
{
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        perror("socket");
        return -1;
    }

    /* Set non-blocking for connect */
    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, host, &addr.sin_addr) <= 0)
    {
        fprintf(stderr, "Invalid address: %s\n", host);
        close(sock);
        return -1;
    }

    int ret = connect(sock, (struct sockaddr *)&addr, sizeof(addr));
    if (ret < 0 && errno != EINPROGRESS)
    {
        perror("connect");
        close(sock);
        return -1;
    }

    if (ret < 0)
    {
        /* Wait for connection with timeout */
        struct pollfd pfd;
        pfd.fd = sock;
        pfd.events = POLLOUT;

        ret = poll(&pfd, 1, timeout_ms);
        if (ret <= 0)
        {
            if (ret == 0)
                fprintf(stderr, "Connection timeout\n");
            else
                perror("poll");
            close(sock);
            return -1;
        }

        /* Check for connection error */
        int error = 0;
        socklen_t len = sizeof(error);
        getsockopt(sock, SOL_SOCKET, SO_ERROR, &error, &len);
        if (error != 0)
        {
            fprintf(stderr, "Connection failed: %s\n", strerror(error));
            close(sock);
            return -1;
        }
    }

    /* Set back to blocking */
    fcntl(sock, F_SETFL, flags);

    /* Set socket options */
    int one = 1;
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

    /* Increase socket buffer for better throughput */
    int bufsize = 256 * 1024;  /* 256KB */
    setsockopt(sock, SOL_SOCKET, SO_SNDBUF, &bufsize, sizeof(bufsize));
    setsockopt(sock, SOL_SOCKET, SO_RCVBUF, &bufsize, sizeof(bufsize));

    set_socket_timeout(sock, timeout_ms);

    return sock;
}

static int send_all(int sock, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    size_t sent = 0;

    while (sent < len && !g_abort_requested)
    {
        ssize_t n = send(sock, p + sent, len - sent, 0);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            perror("send");
            return -1;
        }
        sent += n;
    }

    return g_abort_requested ? -1 : 0;
}

static int recv_all(int sock, void *data, size_t len, int timeout_ms)
{
    uint8_t *p = (uint8_t *)data;
    size_t received = 0;

    struct pollfd pfd;
    pfd.fd = sock;
    pfd.events = POLLIN;

    while (received < len && !g_abort_requested)
    {
        int ret = poll(&pfd, 1, timeout_ms);
        if (ret < 0)
        {
            if (errno == EINTR)
                continue;
            perror("poll");
            return -1;
        }
        if (ret == 0)
        {
            fprintf(stderr, "Receive timeout\n");
            return -1;
        }

        ssize_t n = recv(sock, p + received, len - received, 0);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            perror("recv");
            return -1;
        }
        if (n == 0)
        {
            fprintf(stderr, "Connection closed by peer\n");
            return -1;
        }
        received += n;
    }

    return g_abort_requested ? -1 : 0;
}

/*******************************************************************************
 * Protocol Implementation
 ******************************************************************************/

static int send_abort(int sock)
{
    uint8_t cmd = TCP_CMD_ABORT;
    return send_all(sock, &cmd, 1);
}

static int send_start(int sock, uint32_t total_size, uint32_t block_size)
{
    uint8_t buf[9];
    buf[0] = TCP_CMD_START;
    buf[1] = (total_size >> 0) & 0xFF;
    buf[2] = (total_size >> 8) & 0xFF;
    buf[3] = (total_size >> 16) & 0xFF;
    buf[4] = (total_size >> 24) & 0xFF;
    buf[5] = (block_size >> 0) & 0xFF;
    buf[6] = (block_size >> 8) & 0xFF;
    buf[7] = (block_size >> 16) & 0xFF;
    buf[8] = (block_size >> 24) & 0xFF;

    return send_all(sock, buf, 9);
}

static int send_data_block(int sock, const uint8_t *data, uint32_t len)
{
    /* Send raw data bytes - no header needed */
    return send_all(sock, data, len);
}

static int send_end(int sock)
{
    uint8_t cmd = TCP_CMD_END;
    return send_all(sock, &cmd, 1);
}

static int recv_ack(int sock)
{
    uint8_t rsp;
    if (recv_all(sock, &rsp, 1, TCP_TEST_TIMEOUT_MS) < 0)
        return -1;

    if (rsp == TCP_RSP_ACK)
        return 0;

    if (rsp == TCP_RSP_ERROR)
    {
        uint8_t err;
        recv_all(sock, &err, 1, 1000);
        fprintf(stderr, "Board returned error: 0x%02X\n", err);
        return -1;
    }

    fprintf(stderr, "Unexpected response: 0x%02X\n", rsp);
    return -1;
}

static int recv_crc_result(int sock, uint32_t *crc, uint32_t *time_ms)
{
    uint8_t buf[9];
    if (recv_all(sock, buf, 9, TCP_TEST_TIMEOUT_MS) < 0)
        return -1;

    if (buf[0] == TCP_RSP_CRC)
    {
        *crc = buf[1] | (buf[2] << 8) | (buf[3] << 16) | (buf[4] << 24);
        *time_ms = buf[5] | (buf[6] << 8) | (buf[7] << 16) | (buf[8] << 24);
        return 0;
    }

    if (buf[0] == TCP_RSP_ERROR)
    {
        fprintf(stderr, "Board returned error: 0x%02X\n", buf[1]);
        return -1;
    }

    fprintf(stderr, "Unexpected response: 0x%02X\n", buf[0]);
    return -1;
}

/*******************************************************************************
 * Test Execution
 ******************************************************************************/

static int run_test(const char *host, uint32_t test_size, uint32_t block_size)
{
    int ret = -1;
    uint8_t *data = NULL;

    printf("Connecting to %s:%d...\n", host, TCP_TEST_PORT);

    g_sock = connect_with_timeout(host, TCP_TEST_PORT, 5000);
    if (g_sock < 0)
    {
        return -1;
    }

    printf("Connected. Test size: %u bytes, block size: %u bytes\n", test_size, block_size);

    /* Allocate and fill test data */
    data = malloc(test_size);
    if (data == NULL)
    {
        fprintf(stderr, "Failed to allocate %u bytes\n", test_size);
        goto cleanup;
    }

    /* Fill with pseudo-random data */
    uint32_t seed = (uint32_t)time(NULL);
    printf("Generating test data (seed=%u)...\n", seed);
    for (uint32_t i = 0; i < test_size; i++)
    {
        seed = seed * 1103515245 + 12345;
        data[i] = (seed >> 16) & 0xFF;
    }

    /* Calculate local CRC32 */
    printf("Calculating local CRC32...\n");
    uint32_t local_crc = crc32_calc(data, test_size);
    printf("Local CRC32: 0x%08X\n", local_crc);

    /* Send START command */
    printf("Sending START command...\n");
    if (send_start(g_sock, test_size, block_size) < 0)
        goto cleanup;

    if (recv_ack(g_sock) < 0)
        goto cleanup;

    /* Send data blocks */
    printf("Sending data...\n");
    uint32_t sent = 0;
    struct timespec start_time, end_time;
    clock_gettime(CLOCK_MONOTONIC, &start_time);

    while (sent < test_size && !g_abort_requested)
    {
        uint32_t remaining = test_size - sent;
        uint32_t chunk = (remaining < block_size) ? remaining : block_size;

        if (send_data_block(g_sock, data + sent, chunk) < 0)
            goto cleanup;

        sent += chunk;

        /* Progress indicator */
        int percent = (sent * 100) / test_size;
        printf("\rProgress: %3d%% (%u/%u bytes)", percent, sent, test_size);
        fflush(stdout);
    }

    if (g_abort_requested)
    {
        printf("\nAbort requested, sending ABORT command...\n");
        send_abort(g_sock);
        recv_ack(g_sock);
        goto cleanup;
    }

    printf("\n");

    /* Send END command and get CRC */
    printf("Sending END command...\n");
    if (send_end(g_sock) < 0)
        goto cleanup;

    uint32_t remote_crc, remote_time;
    if (recv_crc_result(g_sock, &remote_crc, &remote_time) < 0)
        goto cleanup;

    clock_gettime(CLOCK_MONOTONIC, &end_time);

    /* Calculate elapsed time */
    double elapsed_sec = (end_time.tv_sec - start_time.tv_sec) +
                         (end_time.tv_nsec - start_time.tv_nsec) / 1e9;

    /* Print results */
    printf("\n=== Results ===\n");
    printf("Local CRC32:  0x%08X\n", local_crc);
    printf("Remote CRC32: 0x%08X\n", remote_crc);
    printf("CRC Match:    %s\n", (local_crc == remote_crc) ? "YES" : "NO - MISMATCH!");
    printf("Remote time:  %u ms\n", remote_time);
    printf("Total time:   %.3f sec\n", elapsed_sec);
    printf("Throughput:   %.2f MB/s\n", (test_size / (1024.0 * 1024.0)) / elapsed_sec);

    if (local_crc == remote_crc)
    {
        printf("TEST PASSED\n");
        ret = 0;
    }
    else
    {
        printf("TEST FAILED - CRC MISMATCH\n");
        ret = -1;
    }

cleanup:
    if (g_sock >= 0)
    {
        close(g_sock);
        g_sock = -1;
    }
    free(data);

    return ret;
}

/*******************************************************************************
 * Usage and Main
 ******************************************************************************/

static void print_usage(const char *prog)
{
    printf("TCP/IP Performance Test Client\n");
    printf("Usage: %s [options] <host>\n", prog);
    printf("\n");
    printf("Options:\n");
    printf("  -s, --size SIZE     Test size in bytes (default: 1M, max: 16M)\n");
    printf("                      Suffixes: K (KB), M (MB)\n");
    printf("  -b, --block SIZE    Block size in bytes (default: 4K)\n");
    printf("                      Suffixes: K (KB), M (MB)\n");
    printf("  -n, --count NUM     Number of tests (0 = continuous, default: 1)\n");
    printf("  -h, --help          Show this help\n");
    printf("\n");
    printf("Example:\n");
    printf("  %s -s 1M -b 4K -n 5 10.0.1.1\n", prog);
    printf("  %s --size=16M --block=64K --count=0 10.0.1.1\n", prog);
}

static uint32_t parse_size(const char *str)
{
    char *endptr;
    unsigned long val = strtoul(str, &endptr, 10);

    if (*endptr == 'K' || *endptr == 'k')
        val *= 1024;
    else if (*endptr == 'M' || *endptr == 'm')
        val *= 1024 * 1024;

    return (uint32_t)val;
}

int main(int argc, char *argv[])
{
    uint32_t test_size = 1024 * 1024;  /* 1 MB default */
    uint32_t block_size = 4096;         /* 4 KB default */
    int test_count = 1;
    const char *host = NULL;

    static struct option long_options[] = {
        {"size",  required_argument, 0, 's'},
        {"block", required_argument, 0, 'b'},
        {"count", required_argument, 0, 'n'},
        {"help",  no_argument,       0, 'h'},
        {0, 0, 0, 0}
    };

    int opt;
    while ((opt = getopt_long(argc, argv, "s:b:n:h", long_options, NULL)) != -1)
    {
        switch (opt)
        {
            case 's':
                test_size = parse_size(optarg);
                break;
            case 'b':
                block_size = parse_size(optarg);
                break;
            case 'n':
                test_count = atoi(optarg);
                break;
            case 'h':
                print_usage(argv[0]);
                return 0;
            default:
                print_usage(argv[0]);
                return 1;
        }
    }

    if (optind >= argc)
    {
        fprintf(stderr, "Error: Host address required\n\n");
        print_usage(argv[0]);
        return 1;
    }

    host = argv[optind];

    /* Validate parameters */
    if (test_size == 0 || test_size > TCP_TEST_MAX_SIZE)
    {
        fprintf(stderr, "Error: Test size must be 1 to %u bytes\n", TCP_TEST_MAX_SIZE);
        return 1;
    }

    if (block_size < 64 || block_size > 65536)
    {
        fprintf(stderr, "Error: Block size must be 64 to 65536 bytes\n");
        return 1;
    }

    /* Build CRC32 table */
    crc32_build_table();

    /* Setup signal handlers */
    setup_signals();

    printf("TCP/IP Performance Test Client\n");
    printf("Host: %s:%d\n", host, TCP_TEST_PORT);
    printf("Test size: %u bytes (%.2f MB)\n", test_size, test_size / (1024.0 * 1024.0));
    printf("Block size: %u bytes\n", block_size);
    if (test_count == 0)
        printf("Test count: continuous\n");
    else
        printf("Test count: %d\n", test_count);
    printf("Press Ctrl-C to abort\n");
    printf("\n");

    int tests_run = 0;
    int tests_passed = 0;
    int tests_failed = 0;

    while (!g_abort_requested && (test_count == 0 || tests_run < test_count))
    {
        tests_run++;
        printf("=== Test %d ", tests_run);
        if (test_count > 0)
            printf("of %d ", test_count);
        printf("===\n");

        if (run_test(host, test_size, block_size) == 0)
        {
            tests_passed++;
        }
        else
        {
            tests_failed++;
            if (g_abort_requested)
                break;
        }

        printf("\n");

        /* Small delay between tests */
        if (!g_abort_requested && (test_count == 0 || tests_run < test_count))
        {
            usleep(500000);  /* 500ms */
        }
    }

    printf("\n=== Summary ===\n");
    printf("Tests run:    %d\n", tests_run);
    printf("Tests passed: %d\n", tests_passed);
    printf("Tests failed: %d\n", tests_failed);

    if (g_abort_requested)
    {
        printf("(Aborted by user)\n");
    }

    return (tests_failed > 0) ? 1 : 0;
}
