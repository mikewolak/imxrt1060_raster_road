/*
 * Copyright 2024
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * SDRAM Driver for MIMXRT1060-EVK
 * IS42S16160J-6BLI 32MB SDRAM @ 0x80000000
 */

#include "sdram.h"
#include "fsl_semc.h"
#include "fsl_clock.h"

/*******************************************************************************
 * Code
 ******************************************************************************/

status_t SDRAM_Init(void)
{
    semc_config_t config;
    semc_sdram_config_t sdramconfig;
    uint32_t clockFrq = CLOCK_GetFreq(kCLOCK_SemcClk);

    /* Initialize configure structures to zero */
    memset(&config, 0, sizeof(semc_config_t));
    memset(&sdramconfig, 0, sizeof(semc_sdram_config_t));

    /* Initialize SEMC */
    SEMC_GetDefaultConfig(&config);
    config.dqsMode = kSEMC_Loopbackdqspad;
    SEMC_Init(SEMC, &config);

    /* Configure SDRAM - IS42S16160J 32MB */
    sdramconfig.csxPinMux           = kSEMC_MUXCSX0;
    sdramconfig.address             = SDRAM_BASE_ADDRESS;
    sdramconfig.memsize_kbytes      = SDRAM_SIZE_BYTES / 1024;
    sdramconfig.portSize            = kSEMC_PortSize16Bit;
    sdramconfig.burstLen            = kSEMC_Sdram_BurstLen8;
    sdramconfig.columnAddrBitNum    = kSEMC_SdramColunm_9bit;
    sdramconfig.casLatency          = kSEMC_LatencyThree;
    sdramconfig.tPrecharge2Act_Ns   = SDRAM_PRECHARGE_NS;
    sdramconfig.tAct2ReadWrite_Ns   = SDRAM_ACT2RW_NS;
    sdramconfig.tRefreshRecovery_Ns = SDRAM_REFRESH_REC_NS;
    sdramconfig.tWriteRecovery_Ns   = SDRAM_WRITE_REC_NS;
    sdramconfig.tCkeOff_Ns          = SDRAM_CKE_OFF_NS;
    sdramconfig.tAct2Prechage_Ns    = SDRAM_ACT2PRE_NS;
    sdramconfig.tSelfRefRecovery_Ns = SDRAM_SELF_REF_REC_NS;
    sdramconfig.tRefresh2Refresh_Ns = SDRAM_REF2REF_NS;
    sdramconfig.tAct2Act_Ns         = SDRAM_ACT2ACT_NS;
    sdramconfig.tPrescalePeriod_Ns  = 160 * (1000000000 / clockFrq);
    sdramconfig.refreshPeriod_nsPerRow = SDRAM_REFRESH_PERIOD_NS;
    sdramconfig.refreshUrgThreshold = sdramconfig.refreshPeriod_nsPerRow;
    sdramconfig.refreshBurstLen     = 1;

    return SEMC_ConfigureSDRAM(SEMC, kSEMC_SDRAM_CS0, &sdramconfig, clockFrq);
}

void SDRAM_ConfigureMPU(void)
{
    /* Disable MPU */
    ARM_MPU_Disable();

    /* Region 9: SDRAM 32MB as Normal, Write-Back, Write-Allocate
     *
     * This is critical for performance. The default MPU config sets
     * SDRAM as "Device" memory (TEX=2,C=0,B=0) which prevents caching
     * and kills throughput. After SDRAM is initialized, we change it
     * to Normal Write-Back cacheable (TEX=0,C=1,B=1).
     *
     * ARM_MPU_RASR parameters:
     *   DisableExec=0, AccessPermission=FULL, TypeExtField=0,
     *   IsShareable=0, IsCacheable=1, IsBufferable=1,
     *   SubRegionDisable=0, Size=32MB
     */
    MPU->RBAR = ARM_MPU_RBAR(9, SDRAM_BASE_ADDRESS);
    MPU->RASR = ARM_MPU_RASR(0, ARM_MPU_AP_FULL, 0, 0, 1, 1, 0, ARM_MPU_REGION_SIZE_32MB);

    /* Re-enable MPU */
    ARM_MPU_Enable(MPU_CTRL_PRIVDEFENA_Msk);

    /* Ensure MPU settings take effect */
    __DSB();
    __ISB();
}
