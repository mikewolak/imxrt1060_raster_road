/*
 * SD Card I/O Benchmark
 *
 * Performance results (128GB exFAT card, SDR25 mode @ 49.5MHz):
 *   Write:              35.90 MB/s (100MB test)
 *   Read with verify:   28.07 MB/s
 *   Read without verify: 55.58 MB/s
 *
 * Enable SD_BENCHMARK_ENABLED to run benchmark at boot.
 */

#ifndef _SD_BENCHMARK_H_
#define _SD_BENCHMARK_H_

/* Uncomment to enable SD benchmark at boot */
/* #define SD_BENCHMARK_ENABLED */

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*!
 * @brief Run write benchmark
 * @param sizeMB Size in megabytes to write
 * @return true if successful
 */
bool SDBenchmark_WriteTest(uint32_t sizeMB);

/*!
 * @brief Run read benchmark
 * @param sizeMB Size in megabytes to read
 * @param verify true to verify data integrity
 * @return true if successful (and verified if requested)
 */
bool SDBenchmark_ReadTest(uint32_t sizeMB, bool verify);

/*!
 * @brief Run full benchmark suite (100MB write, read with verify, read without verify)
 */
void SDBenchmark_RunAll(void);

#ifdef __cplusplus
}
#endif

#endif /* _SD_BENCHMARK_H_ */
