/*
 * Copyright 2024
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * SDRAM Driver for MIMXRT1060-EVK
 * IS42S16160J-6BLI 32MB SDRAM @ 0x80000000
 */

#ifndef _SDRAM_H_
#define _SDRAM_H_

#include "fsl_common.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* SDRAM memory map */
#define SDRAM_BASE_ADDRESS      (0x80000000U)
#define SDRAM_SIZE_BYTES        (32U * 1024U * 1024U)  /* 32MB */
#define SDRAM_SIZE_WORDS        (SDRAM_SIZE_BYTES / 4U)
#define SDRAM_END_ADDRESS       (SDRAM_BASE_ADDRESS + SDRAM_SIZE_BYTES)

/* IS42S16160J timing parameters (at 166MHz max) */
#define SDRAM_PRECHARGE_NS      18U     /* tRP - Row Precharge Time */
#define SDRAM_ACT2RW_NS         18U     /* tRCD - RAS to CAS Delay */
#define SDRAM_REFRESH_REC_NS    67U     /* tRC - Row Cycle Time */
#define SDRAM_WRITE_REC_NS      12U     /* tWR - Write Recovery Time */
#define SDRAM_CKE_OFF_NS        42U     /* tCKE - CKE min pulse width */
#define SDRAM_ACT2PRE_NS        42U     /* tRAS - Active to Precharge */
#define SDRAM_SELF_REF_REC_NS   67U     /* tXSR - Self Refresh Exit */
#define SDRAM_REF2REF_NS        60U     /* tRFC - Refresh Cycle Time */
#define SDRAM_ACT2ACT_NS        60U     /* tRC - Row Cycle Time */

/* Refresh rate: 64ms / 8192 rows = 7.8us per row */
#define SDRAM_REFRESH_PERIOD_NS (64U * 1000000U / 8192U)

/*******************************************************************************
 * API
 ******************************************************************************/

#if defined(__cplusplus)
extern "C" {
#endif

/*!
 * @brief Initialize SDRAM via SEMC controller.
 *
 * Configures the SEMC peripheral for the IS42S16160J 32MB SDRAM.
 * Must be called after clocks are initialized but before MPU SDRAM region
 * is set to Normal memory type.
 *
 * @return kStatus_Success if initialization successful, error otherwise.
 */
status_t SDRAM_Init(void);

/*!
 * @brief Configure MPU for SDRAM as cacheable Normal memory.
 *
 * After SDRAM is initialized, this function updates MPU Region 9 to mark
 * the SDRAM region as Normal Write-Back cacheable memory instead of Device
 * memory. This is critical for performance - Device memory type prevents
 * caching and dramatically reduces throughput.
 *
 * WARNING: Must only be called AFTER SDRAM_Init() succeeds. Calling before
 * SDRAM is initialized can cause speculative access faults.
 */
void SDRAM_ConfigureMPU(void);

/*!
 * @brief Get SDRAM base address.
 * @return Base address of SDRAM (0x80000000).
 */
static inline uint32_t SDRAM_GetBaseAddress(void)
{
    return SDRAM_BASE_ADDRESS;
}

/*!
 * @brief Get SDRAM size in bytes.
 * @return Size of SDRAM in bytes (32MB).
 */
static inline uint32_t SDRAM_GetSizeBytes(void)
{
    return SDRAM_SIZE_BYTES;
}

#if defined(__cplusplus)
}
#endif

#endif /* _SDRAM_H_ */
