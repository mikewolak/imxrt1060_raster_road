/*
 * SD Card I/O Benchmark
 * Tests read/write performance with large sequential transfers
 */

#include "sd_benchmark.h"
#include "sd_manager.h"
#include "ff.h"
#include "fsl_debug_console.h"
#include <string.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Test file path */
#define BENCHMARK_FILE      "0:/benchmark.dat"

/* Buffer size - use 32KB aligned buffer for optimal DMA */
#define BUFFER_SIZE         (32 * 1024)

/* Test size - 100MB */
#define TEST_SIZE_MB        100
#define TEST_SIZE_BYTES     ((uint32_t)TEST_SIZE_MB * 1024 * 1024)

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* Aligned buffer for DMA transfers */
AT_NONCACHEABLE_SECTION_ALIGN(static uint8_t s_buffer[BUFFER_SIZE], 32);

/* Test pattern for verification */
static uint32_t s_pattern = 0xDEADBEEF;

/*******************************************************************************
 * Code
 ******************************************************************************/

/* Use Timer_GetUs from main.c */
extern uint32_t Timer_GetUs(void);

static void FillBuffer(uint8_t *buf, uint32_t size, uint32_t offset)
{
    uint32_t *p = (uint32_t *)buf;
    uint32_t count = size / 4;

    for (uint32_t i = 0; i < count; i++)
    {
        p[i] = s_pattern ^ (offset + i * 4);
    }
}

static bool VerifyBuffer(uint8_t *buf, uint32_t size, uint32_t offset)
{
    uint32_t *p = (uint32_t *)buf;
    uint32_t count = size / 4;

    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t expected = s_pattern ^ (offset + i * 4);
        if (p[i] != expected)
        {
            PRINTF("Verify error at offset 0x%08X: got 0x%08X, expected 0x%08X\r\n",
                   offset + i * 4, p[i], expected);
            return false;
        }
    }
    return true;
}

bool SDBenchmark_WriteTest(uint32_t sizeMB)
{
    FIL file;
    FRESULT res;
    UINT bytesWritten;
    uint32_t totalBytes = sizeMB * 1024 * 1024;
    uint32_t offset = 0;
    uint32_t startTime, endTime, elapsedUs;
    uint32_t speedKBps;

    if (!SDManager_IsMounted())
    {
        PRINTF("SD card not mounted\r\n");
        return false;
    }

    PRINTF("\r\n=== SD Write Benchmark ===\r\n");
    PRINTF("Test size: %u MB\r\n", sizeMB);
    PRINTF("Buffer size: %d KB\r\n", BUFFER_SIZE / 1024);

    /* Create/overwrite test file */
    res = f_open(&file, BENCHMARK_FILE, FA_WRITE | FA_CREATE_ALWAYS);
    if (res != FR_OK)
    {
        PRINTF("Failed to create file: %d\r\n", res);
        return false;
    }

    PRINTF("Writing %u MB...\r\n", sizeMB);

    startTime = Timer_GetUs();

    while (offset < totalBytes)
    {
        uint32_t chunkSize = BUFFER_SIZE;
        if (offset + chunkSize > totalBytes)
        {
            chunkSize = totalBytes - offset;
        }

        /* Fill buffer with verifiable pattern */
        FillBuffer(s_buffer, chunkSize, offset);

        /* Write to file */
        res = f_write(&file, s_buffer, chunkSize, &bytesWritten);
        if (res != FR_OK || bytesWritten != chunkSize)
        {
            PRINTF("Write error at offset %u: res=%d, written=%u\r\n",
                   offset, res, bytesWritten);
            f_close(&file);
            return false;
        }

        offset += chunkSize;

        /* Progress every 10MB */
        if ((offset % (10 * 1024 * 1024)) == 0)
        {
            PRINTF("  %u MB written...\r\n", offset / (1024 * 1024));
        }
    }

    /* Sync to ensure all data is flushed */
    f_sync(&file);

    endTime = Timer_GetUs();
    elapsedUs = endTime - startTime;

    f_close(&file);

    /* Calculate speed */
    if (elapsedUs > 0)
    {
        /* Speed in KB/s = (bytes * 1000000) / (us * 1024) = bytes * 976 / us */
        speedKBps = (uint32_t)(((uint64_t)totalBytes * 1000000ULL) / ((uint64_t)elapsedUs * 1024ULL));

        PRINTF("\r\nWrite Results:\r\n");
        PRINTF("  Total: %u bytes\r\n", totalBytes);
        PRINTF("  Time:  %u.%03u seconds\r\n", elapsedUs / 1000000, (elapsedUs % 1000000) / 1000);
        PRINTF("  Speed: %u KB/s (%u.%02u MB/s)\r\n",
               speedKBps, speedKBps / 1024, (speedKBps % 1024) * 100 / 1024);
    }

    return true;
}

bool SDBenchmark_ReadTest(uint32_t sizeMB, bool verify)
{
    FIL file;
    FRESULT res;
    UINT bytesRead;
    uint32_t totalBytes = sizeMB * 1024 * 1024;
    uint32_t offset = 0;
    uint32_t startTime, endTime, elapsedUs;
    uint32_t speedKBps;
    uint32_t errors = 0;

    if (!SDManager_IsMounted())
    {
        PRINTF("SD card not mounted\r\n");
        return false;
    }

    PRINTF("\r\n=== SD Read Benchmark ===\r\n");
    PRINTF("Test size: %u MB\r\n", sizeMB);
    PRINTF("Verify: %s\r\n", verify ? "Yes" : "No");

    /* Open test file */
    res = f_open(&file, BENCHMARK_FILE, FA_READ);
    if (res != FR_OK)
    {
        PRINTF("Failed to open file: %d\r\n", res);
        return false;
    }

    /* Check file size */
    if (f_size(&file) < totalBytes)
    {
        PRINTF("File too small: %u bytes (need %u)\r\n",
               (uint32_t)f_size(&file), totalBytes);
        f_close(&file);
        return false;
    }

    PRINTF("Reading %u MB...\r\n", sizeMB);

    startTime = Timer_GetUs();

    while (offset < totalBytes)
    {
        uint32_t chunkSize = BUFFER_SIZE;
        if (offset + chunkSize > totalBytes)
        {
            chunkSize = totalBytes - offset;
        }

        /* Read from file */
        res = f_read(&file, s_buffer, chunkSize, &bytesRead);
        if (res != FR_OK || bytesRead != chunkSize)
        {
            PRINTF("Read error at offset %u: res=%d, read=%u\r\n",
                   offset, res, bytesRead);
            f_close(&file);
            return false;
        }

        /* Verify data if requested */
        if (verify)
        {
            if (!VerifyBuffer(s_buffer, chunkSize, offset))
            {
                errors++;
            }
        }

        offset += chunkSize;

        /* Progress every 10MB */
        if ((offset % (10 * 1024 * 1024)) == 0)
        {
            PRINTF("  %u MB read...\r\n", offset / (1024 * 1024));
        }
    }

    endTime = Timer_GetUs();
    elapsedUs = endTime - startTime;

    f_close(&file);

    /* Calculate speed */
    if (elapsedUs > 0)
    {
        speedKBps = (uint32_t)(((uint64_t)totalBytes * 1000000ULL) / ((uint64_t)elapsedUs * 1024ULL));

        PRINTF("\r\nRead Results:\r\n");
        PRINTF("  Total: %u bytes\r\n", totalBytes);
        PRINTF("  Time:  %u.%03u seconds\r\n", elapsedUs / 1000000, (elapsedUs % 1000000) / 1000);
        PRINTF("  Speed: %u KB/s (%u.%02u MB/s)\r\n",
               speedKBps, speedKBps / 1024, (speedKBps % 1024) * 100 / 1024);

        if (verify)
        {
            PRINTF("  Errors: %u\r\n", errors);
        }
    }

    return (errors == 0);
}

void SDBenchmark_RunAll(void)
{
    PRINTF("\r\n");
    PRINTF("########################################\r\n");
    PRINTF("# SD Card I/O Benchmark\r\n");
    PRINTF("########################################\r\n");

    /* Run write test */
    if (!SDBenchmark_WriteTest(TEST_SIZE_MB))
    {
        PRINTF("Write test FAILED\r\n");
        return;
    }

    /* Run read test with verification */
    if (!SDBenchmark_ReadTest(TEST_SIZE_MB, true))
    {
        PRINTF("Read test FAILED\r\n");
        return;
    }

    /* Run read test without verification (pure speed) */
    SDBenchmark_ReadTest(TEST_SIZE_MB, false);

    /* Clean up */
    f_unlink(BENCHMARK_FILE);

    PRINTF("\r\n");
    PRINTF("########################################\r\n");
    PRINTF("# Benchmark Complete\r\n");
    PRINTF("########################################\r\n");
}
