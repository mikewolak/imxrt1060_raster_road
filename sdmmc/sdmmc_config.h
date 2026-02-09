/*
 * SDMMC Configuration for MIMXRT1060-EVK
 * Board-specific SD card configuration with card detect interrupt
 */

#ifndef _SDMMC_CONFIG_H_
#define _SDMMC_CONFIG_H_

#include "fsl_common.h"
#include "fsl_sd.h"
#include "fsl_adapter_gpio.h"
#include "fsl_sdmmc_host.h"
#include "fsl_sdmmc_common.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* USDHC1 base configuration */
#define BOARD_SDMMC_SD_HOST_BASEADDR   USDHC1
#define BOARD_SDMMC_SD_HOST_IRQ        USDHC1_IRQn

/* Card detect GPIO - GPIO2_IO28 (active low - inserted when LOW) */
#define BOARD_SDMMC_SD_CD_GPIO_BASE      GPIO2
#define BOARD_SDMMC_SD_CD_GPIO_PORT      2
#define BOARD_SDMMC_SD_CD_GPIO_PIN       28U
#define BOARD_SDMMC_SD_CD_INTTERUPT_TYPE kHAL_GpioInterruptEitherEdge
#define BOARD_SDMMC_SD_CD_INSERT_LEVEL   (0U)  /* Active low */
#define BOARD_SDMMC_SD_CD_TYPE           kSD_DetectCardByGpioCD
#define BOARD_SDMMC_SD_CARD_DETECT_DEBOUNCE_MS (100U)

/* Power reset GPIO - GPIO1_IO05 */
#define BOARD_SDMMC_SD_POWER_RESET_GPIO_BASE GPIO1
#define BOARD_SDMMC_SD_POWER_RESET_GPIO_PORT 1
#define BOARD_SDMMC_SD_POWER_RESET_GPIO_PIN  5U

/* IO voltage control */
#define BOARD_SDMMC_SD_IO_VOLTAGE_CONTROL_TYPE kSD_IOVoltageCtrlByHost

/* Maximum supported frequencies */
#define BOARD_SDMMC_SD_HOST_SUPPORT_SDR104_FREQ (200000000U)
#define BOARD_SDMMC_SD_HOST_SUPPORT_HS_FREQ     (50000000U)

/* DMA and cache configuration */
#define BOARD_SDMMC_DATA_BUFFER_ALIGN_SIZE         (32U)
#define BOARD_SDMMC_HOST_DMA_DESCRIPTOR_BUFFER_SIZE (32U)
#define BOARD_SDMMC_HOST_CACHE_CONTROL             kSDMMCHOST_CacheControlRWBuffer

/* IRQ priority */
#define BOARD_SDMMC_SD_HOST_IRQ_PRIORITY   (5U)

#if defined(__cplusplus)
extern "C" {
#endif

/*******************************************************************************
 * API
 ******************************************************************************/

/*!
 * @brief Configure SD card with board-specific settings
 * @param card Pointer to sd_card_t structure
 * @param cd Card detect callback (NULL if not using callbacks)
 * @param hostIRQPriority USDHC interrupt priority
 * @param userData User data for card detect callback
 */
void BOARD_SD_Config(void *card, sd_cd_t cd, uint32_t hostIRQPriority, void *userData);

/*!
 * @brief Get current card detect status
 * @return true if card is inserted, false otherwise
 */
bool BOARD_SDCardGetDetectStatus(void);

/*!
 * @brief Initialize card detect GPIO with interrupt
 * @param cd Card detect callback
 * @param userData User data for callback
 */
void BOARD_SDCardDetectInit(sd_cd_t cd, void *userData);

/*!
 * @brief Control SD card power
 * @param enable true to power on, false to power off
 */
void BOARD_SDCardPowerControl(bool enable);

/*!
 * @brief Configure SD I/O pin strength based on frequency
 * @param freq Bus frequency in Hz
 */
void BOARD_SD_Pin_Config(uint32_t freq);

#if defined(__cplusplus)
}
#endif

#endif /* _SDMMC_CONFIG_H_ */
