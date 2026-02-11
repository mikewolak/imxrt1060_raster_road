/*
 * SD Card Boot Image Writer for i.MX RT1060
 * Writes bootable images directly to raw SD card sectors
 */

#include "sd_boot_writer.h"
#include "sd_manager.h"
#include "fsl_sd.h"
#include "fsl_debug_console.h"
#include "sdmmc_config.h"
#include <string.h>

/* External SD card object from sdmmc_config */
extern sd_card_t g_sd;

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Number of sectors for the boot header area (0x1000 / 512 = 8 sectors) */
#define BOOT_HEADER_SECTORS     (SD_BOOT_APP_OFFSET / SD_BOOT_SECTOR_SIZE)

/* Buffer for sector operations - must be aligned for DMA */
AT_NONCACHEABLE_SECTION_ALIGN(static uint8_t s_sectorBuffer[SD_BOOT_SECTOR_SIZE], 32);

/*
 * DCD (Device Configuration Data) for SDRAM initialization
 * This must be executed by the boot ROM before copying the image to SDRAM.
 * Copied from board/dcd.c - initializes clocks, IOMUXC, and SEMC for SDRAM.
 */
static const uint8_t s_dcd_data[] = {
    /* HEADER: Tag=0xD2, Length=0x0410, Version=0x41 */
    0xD2, 0x04, 0x10, 0x41,
    /* COMMANDS */
    /* #1.1-113, command header bytes for merged 'Write - value' command */
    0xCC, 0x03, 0x8C, 0x04,
    /* #1.1, command: write_value, address: CCM_CCGR0, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x68, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.2, command: write_value, address: CCM_CCGR1, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x6C, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.3, command: write_value, address: CCM_CCGR2, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x70, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.4, command: write_value, address: CCM_CCGR3, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x74, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.5, command: write_value, address: CCM_CCGR4, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x78, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.6, command: write_value, address: CCM_CCGR5, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x7C, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.7, command: write_value, address: CCM_CCGR6, value: 0xFFFFFFFF, size: 4 */
    0x40, 0x0F, 0xC0, 0x80, 0xFF, 0xFF, 0xFF, 0xFF,
    /* #1.8, command: write_value, address: CCM_ANALOG_PLL_SYS, value: 0x2001, size: 4 */
    0x40, 0x0D, 0x80, 0x30, 0x00, 0x00, 0x20, 0x01,
    /* #1.9, command: write_value, address: CCM_ANALOG_PFD_528, value: 0x101D101B, size: 4 */
    0x40, 0x0D, 0x81, 0x00, 0x10, 0x1D, 0x10, 0x1B,
    /* #1.10, command: write_value, address: CCM_CBCDR, value: 0x10D40, size: 4 */
    0x40, 0x0F, 0xC0, 0x14, 0x00, 0x01, 0x0D, 0x40,
    /* #1.11-50: IOMUXC_SW_MUX_CTL_PAD_GPIO_EMC_00 through EMC_39 */
    0x40, 0x1F, 0x80, 0x14, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x18, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x1C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x20, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x24, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x28, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x2C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x30, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x34, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x38, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x3C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x40, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x44, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x48, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x4C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x50, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x54, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x58, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x5C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x60, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x64, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x68, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x6C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x70, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x74, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x78, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x7C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x84, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x88, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x8C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x90, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x94, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x98, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0x9C, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0xA0, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0xA4, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0xA8, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x1F, 0x80, 0xAC, 0x00, 0x00, 0x00, 0x00,
    /* #1.50, EMC_39 with value 0x10 */
    0x40, 0x1F, 0x80, 0xB0, 0x00, 0x00, 0x00, 0x10,
    /* #1.51-90: IOMUXC_SW_PAD_CTL_PAD_GPIO_EMC_00 through EMC_39 = 0x110F9 */
    0x40, 0x1F, 0x82, 0x04, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x08, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x0C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x10, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x14, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x18, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x1C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x20, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x24, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x28, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x2C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x30, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x34, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x38, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x3C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x40, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x44, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x48, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x4C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x50, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x54, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x58, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x5C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x60, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x64, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x68, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x6C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x70, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x74, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x78, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x7C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x80, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x84, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x88, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x8C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x90, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x94, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x98, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0x9C, 0x00, 0x01, 0x10, 0xF9,
    0x40, 0x1F, 0x82, 0xA0, 0x00, 0x01, 0x10, 0xF9,
    /* #1.91-113: SEMC configuration */
    0x40, 0x2F, 0x00, 0x00, 0x10, 0x00, 0x00, 0x04,  /* SEMC_MCR */
    0x40, 0x2F, 0x00, 0x08, 0x00, 0x00, 0x00, 0x81,  /* SEMC_BMCR0 */
    0x40, 0x2F, 0x00, 0x0C, 0x00, 0x00, 0x00, 0x81,  /* SEMC_BMCR1 */
    0x40, 0x2F, 0x00, 0x10, 0x80, 0x00, 0x00, 0x1B,  /* SEMC_BR0 */
    0x40, 0x2F, 0x00, 0x14, 0x82, 0x00, 0x00, 0x1B,  /* SEMC_BR1 */
    0x40, 0x2F, 0x00, 0x18, 0x84, 0x00, 0x00, 0x1B,  /* SEMC_BR2 */
    0x40, 0x2F, 0x00, 0x1C, 0x86, 0x00, 0x00, 0x1B,  /* SEMC_BR3 */
    0x40, 0x2F, 0x00, 0x20, 0x90, 0x00, 0x00, 0x21,  /* SEMC_BR4 */
    0x40, 0x2F, 0x00, 0x24, 0xA0, 0x00, 0x00, 0x19,  /* SEMC_BR5 */
    0x40, 0x2F, 0x00, 0x28, 0xA8, 0x00, 0x00, 0x17,  /* SEMC_BR6 */
    0x40, 0x2F, 0x00, 0x2C, 0xA9, 0x00, 0x00, 0x1B,  /* SEMC_BR7 */
    0x40, 0x2F, 0x00, 0x30, 0x00, 0x00, 0x00, 0x21,  /* SEMC_BR8 */
    0x40, 0x2F, 0x00, 0x04, 0x00, 0x00, 0x79, 0xA8,  /* SEMC_IOCR */
    0x40, 0x2F, 0x00, 0x40, 0x00, 0x00, 0x0F, 0x31,  /* SEMC_SDRAMCR0 */
    0x40, 0x2F, 0x00, 0x44, 0x00, 0x65, 0x29, 0x22,  /* SEMC_SDRAMCR1 */
    0x40, 0x2F, 0x00, 0x48, 0x00, 0x01, 0x09, 0x20,  /* SEMC_SDRAMCR2 */
    0x40, 0x2F, 0x00, 0x4C, 0x50, 0x21, 0x0A, 0x08,  /* SEMC_SDRAMCR3 */
    0x40, 0x2F, 0x00, 0x80, 0x00, 0x00, 0x00, 0x21,  /* SEMC_DBICR0 */
    0x40, 0x2F, 0x00, 0x84, 0x00, 0x88, 0x88, 0x88,  /* SEMC_DBICR1 */
    0x40, 0x2F, 0x00, 0x94, 0x00, 0x00, 0x00, 0x02,  /* SEMC_IPCR1 */
    0x40, 0x2F, 0x00, 0x98, 0x00, 0x00, 0x00, 0x00,  /* SEMC_IPCR2 */
    0x40, 0x2F, 0x00, 0x90, 0x80, 0x00, 0x00, 0x00,  /* SEMC_IPCR0 */
    0x40, 0x2F, 0x00, 0x9C, 0xA5, 0x5A, 0x00, 0x0F,  /* SEMC_IPCMD: precharge all */
    /* #2: check_any_bit_set, address: SEMC_INTR, value: 0x01, size: 4 */
    0xCF, 0x00, 0x0C, 0x1C, 0x40, 0x2F, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01,
    /* #3: Auto-refresh commands */
    0xCC, 0x00, 0x14, 0x04,
    0x40, 0x2F, 0x00, 0x90, 0x80, 0x00, 0x00, 0x00,  /* SEMC_IPCR0 */
    0x40, 0x2F, 0x00, 0x9C, 0xA5, 0x5A, 0x00, 0x0C,  /* SEMC_IPCMD: auto-refresh */
    /* #4: check_any_bit_set */
    0xCF, 0x00, 0x0C, 0x1C, 0x40, 0x2F, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01,
    /* #5: Second auto-refresh */
    0xCC, 0x00, 0x14, 0x04,
    0x40, 0x2F, 0x00, 0x90, 0x80, 0x00, 0x00, 0x00,
    0x40, 0x2F, 0x00, 0x9C, 0xA5, 0x5A, 0x00, 0x0C,
    /* #6: check_any_bit_set */
    0xCF, 0x00, 0x0C, 0x1C, 0x40, 0x2F, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01,
    /* #7: Mode register set */
    0xCC, 0x00, 0x1C, 0x04,
    0x40, 0x2F, 0x00, 0xA0, 0x00, 0x00, 0x00, 0x33,  /* SEMC_IPTXDAT */
    0x40, 0x2F, 0x00, 0x90, 0x80, 0x00, 0x00, 0x00,  /* SEMC_IPCR0 */
    0x40, 0x2F, 0x00, 0x9C, 0xA5, 0x5A, 0x00, 0x0A,  /* SEMC_IPCMD: mode set */
    /* #8: check_any_bit_set */
    0xCF, 0x00, 0x0C, 0x1C, 0x40, 0x2F, 0x00, 0x3C, 0x00, 0x00, 0x00, 0x01,
    /* #9: Enable refresh */
    0xCC, 0x00, 0x0C, 0x04, 0x40, 0x2F, 0x00, 0x4C, 0x50, 0x21, 0x0A, 0x09
};

#define SD_BOOT_DCD_SIZE    sizeof(s_dcd_data)

/* CRC32 lookup table */
static uint32_t s_crc32Table[256];
static bool s_crc32Initialized = false;

/*******************************************************************************
 * Code
 ******************************************************************************/

/* Initialize CRC32 lookup table (IEEE 802.3 polynomial) */
static void InitCRC32Table(void)
{
    if (s_crc32Initialized)
        return;

    for (uint32_t i = 0; i < 256; i++)
    {
        uint32_t crc = i;
        for (int j = 0; j < 8; j++)
        {
            if (crc & 1)
                crc = (crc >> 1) ^ 0xEDB88320;
            else
                crc >>= 1;
        }
        s_crc32Table[i] = crc;
    }
    s_crc32Initialized = true;
}

uint32_t SDBootWriter_CRC32(const uint8_t *data, uint32_t len)
{
    InitCRC32Table();

    uint32_t crc = 0xFFFFFFFF;
    for (uint32_t i = 0; i < len; i++)
    {
        crc = s_crc32Table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFF;
}

void SDBootWriter_Init(void)
{
    InitCRC32Table();
    PRINTF("SD Boot Writer initialized\r\n");
}

sd_boot_writer_result_t SDBootWriter_Write(
    const uint8_t *firmware,
    uint32_t size,
    uint32_t entry_offset,
    uint32_t load_addr)
{
    status_t status;
    uint32_t sector;
    uint32_t totalSectors;
    uint32_t imageSize;

    /* Validate parameters */
    if (firmware == NULL || size == 0)
    {
        return kSDBootWriter_InvalidSize;
    }

    if (size > SD_BOOT_MAX_FIRMWARE_SIZE)
    {
        PRINTF("Firmware too large: %u bytes (max %u)\r\n", size, SD_BOOT_MAX_FIRMWARE_SIZE);
        return kSDBootWriter_InvalidSize;
    }

    /* Check SD card is available (must be initialized, not necessarily mounted) */
    if (!SDManager_IsCardReady())
    {
        PRINTF("SD card not ready\r\n");
        return kSDBootWriter_CardNotMounted;
    }

    /* Use default load address if not specified */
    if (load_addr == 0)
    {
        load_addr = SD_BOOT_DEFAULT_LOAD_ADDR;
    }

    /* Calculate total image size (header + firmware) and sectors needed */
    imageSize = SD_BOOT_APP_OFFSET + size;
    totalSectors = (imageSize + SD_BOOT_SECTOR_SIZE - 1) / SD_BOOT_SECTOR_SIZE;

    PRINTF("Writing boot image:\r\n");
    PRINTF("  Firmware size: %u bytes\r\n", size);
    PRINTF("  Load address:  0x%08X\r\n", load_addr);
    PRINTF("  Entry point:   0x%08X\r\n", load_addr + entry_offset);
    PRINTF("  Total sectors: %u\r\n", totalSectors);

    /* Full power cycle before writing to reset card state completely */
    PRINTF("Power cycling SD card for write...\r\n");
    SD_CardDeinit(&g_sd);
    SD_SetCardPower(&g_sd, false);
    SDK_DelayAtLeastUs(100000, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);  /* 100ms power off */
    SD_SetCardPower(&g_sd, true);
    SDK_DelayAtLeastUs(200000, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);  /* 200ms settle */

    status = SD_CardInit(&g_sd);
    if (status != kStatus_Success)
    {
        PRINTF("Card re-init failed: %d\r\n", status);
        return kSDBootWriter_CardNotMounted;
    }

    /* Verify card is ready with a test read */
    PRINTF("Testing card read...\r\n");
    status = SD_ReadBlocks(&g_sd, s_sectorBuffer, 0, 1);
    if (status != kStatus_Success)
    {
        PRINTF("Test read failed: %d\r\n", status);
        return kSDBootWriter_ReadError;
    }
    PRINTF("Card ready, starting write...\r\n");

    /* Build and write boot header sectors (sectors 0-7) */
    PRINTF("Writing boot headers...\r\n");

    for (sector = 0; sector < BOOT_HEADER_SECTORS; sector++)
    {
        uint32_t offset = sector * SD_BOOT_SECTOR_SIZE;

        /* Clear sector buffer */
        memset(s_sectorBuffer, 0, SD_BOOT_SECTOR_SIZE);

        /* Sector 2 (offset 0x400) contains IVT */
        if (offset <= SD_BOOT_IVT_OFFSET &&
            offset + SD_BOOT_SECTOR_SIZE > SD_BOOT_IVT_OFFSET)
        {
            uint32_t ivtPos = SD_BOOT_IVT_OFFSET - offset;
            sd_boot_ivt_t *ivt = (sd_boot_ivt_t *)&s_sectorBuffer[ivtPos];

            /* IVT structure setup
             * Note: boot_data, self, and dcd pointers must reference the DTCM
             * address where the boot ROM loads the initial 4KB header block.
             * The entry point references the final SDRAM load address.
             */
            ivt->hdr = SD_BOOT_IVT_HEADER;
            ivt->entry = load_addr + entry_offset;  /* Entry point in final location */
            ivt->reserved1 = 0;
            /* DCD pointer - only if loading to SDRAM (0x80000000+) */
            if (load_addr >= 0x80000000)
            {
                ivt->dcd = SD_BOOT_INITIAL_LOAD_ADDR + SD_BOOT_DCD_OFFSET;
                PRINTF("  DCD @ 0x%08X (in DTCM for boot ROM)\r\n", ivt->dcd);
            }
            else
            {
                ivt->dcd = 0;  /* No DCD needed for internal RAM */
            }
            /* boot_data and self point to DTCM where boot ROM loads header */
            ivt->boot_data = SD_BOOT_INITIAL_LOAD_ADDR + SD_BOOT_BOOTDATA_OFFSET;
            ivt->self = SD_BOOT_INITIAL_LOAD_ADDR + SD_BOOT_IVT_OFFSET;
            ivt->csf = 0;  /* Unsigned image */
            ivt->reserved2 = 0;

            PRINTF("  IVT @ sector %u: entry=0x%08X\r\n", sector, ivt->entry);
        }

        /* Sector 2 also contains boot_data (at offset 0x420) */
        if (offset <= SD_BOOT_BOOTDATA_OFFSET &&
            offset + SD_BOOT_SECTOR_SIZE > SD_BOOT_BOOTDATA_OFFSET)
        {
            uint32_t bdPos = SD_BOOT_BOOTDATA_OFFSET - offset;
            sd_boot_data_t *bd = (sd_boot_data_t *)&s_sectorBuffer[bdPos];

            /* boot_data.start is where boot ROM copies the SD image.
             * Firmware is at SD offset 0x1000, so to place it at load_addr,
             * we start copying at load_addr - 0x1000 */
            bd->start = load_addr - SD_BOOT_APP_OFFSET;
            bd->size = imageSize;
            bd->plugin = 0;
            bd->placeholder = 0xFFFFFFFF;

            PRINTF("  boot_data @ sector %u: start=0x%08X, size=%u\r\n",
                   sector, bd->start, bd->size);
        }

        /* Write DCD data (starts at offset 0x430, ~1040 bytes) - only for SDRAM */
        if (load_addr >= 0x80000000)
        {
            uint32_t dcdEnd = SD_BOOT_DCD_OFFSET + SD_BOOT_DCD_SIZE;
            if (offset < dcdEnd && offset + SD_BOOT_SECTOR_SIZE > SD_BOOT_DCD_OFFSET)
            {
                /* Calculate which part of DCD falls in this sector */
                uint32_t dcdStart = (offset > SD_BOOT_DCD_OFFSET) ? 0 : (SD_BOOT_DCD_OFFSET - offset);
                uint32_t dcdSrcOffset = (offset > SD_BOOT_DCD_OFFSET) ? (offset - SD_BOOT_DCD_OFFSET) : 0;
                uint32_t dcdCopyLen = SD_BOOT_DCD_SIZE - dcdSrcOffset;
                if (dcdCopyLen > SD_BOOT_SECTOR_SIZE - dcdStart)
                    dcdCopyLen = SD_BOOT_SECTOR_SIZE - dcdStart;

                memcpy(&s_sectorBuffer[dcdStart], &s_dcd_data[dcdSrcOffset], dcdCopyLen);
                PRINTF("  DCD data @ sector %u: %u bytes\r\n", sector, dcdCopyLen);
            }
        }

        /* Write sector - SDK handles busy polling internally */
        PRINTF("  Writing sector %u...\r\n", sector);
        status = SD_WriteBlocks(&g_sd, s_sectorBuffer, sector, 1);
        if (status != kStatus_Success)
        {
            PRINTF("Write failed at sector %u: status=%d\r\n", sector, status);
            return kSDBootWriter_WriteError;
        }

        /* Small delay between writes to let card program */
        SDK_DelayAtLeastUs(1000, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);  /* 1ms */
    }

    /* Write firmware data starting at sector 8 (offset 0x1000) */
    PRINTF("Writing firmware data...\r\n");

    uint32_t firmwareOffset = 0;
    sector = BOOT_HEADER_SECTORS;

    while (firmwareOffset < size)
    {
        uint32_t chunkSize = size - firmwareOffset;
        if (chunkSize > SD_BOOT_SECTOR_SIZE)
            chunkSize = SD_BOOT_SECTOR_SIZE;

        /* Copy firmware data to aligned buffer */
        memset(s_sectorBuffer, 0xFF, SD_BOOT_SECTOR_SIZE);  /* Pad with 0xFF */
        memcpy(s_sectorBuffer, &firmware[firmwareOffset], chunkSize);

        /* Write sector - SDK handles busy polling internally */
        status = SD_WriteBlocks(&g_sd, s_sectorBuffer, sector, 1);
        if (status != kStatus_Success)
        {
            PRINTF("Write failed at sector %u: %d\r\n", sector, status);
            return kSDBootWriter_WriteError;
        }

        firmwareOffset += chunkSize;
        sector++;

        /* Progress every 256KB */
        if ((firmwareOffset & 0x3FFFF) == 0)
        {
            PRINTF("  %u KB written...\r\n", firmwareOffset / 1024);
        }
    }

    /* Final delay to ensure last write completes */
    SDK_DelayAtLeastUs(50000, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY);  /* 50ms */

    PRINTF("Boot image written successfully: %u sectors\r\n", sector);
    return kSDBootWriter_Success;
}

sd_boot_writer_result_t SDBootWriter_Verify(
    const uint8_t *firmware,
    uint32_t size)
{
    status_t status;
    uint32_t sector;
    uint32_t firmwareOffset;
    uint32_t errors = 0;

    if (!SDManager_IsCardReady())
    {
        return kSDBootWriter_CardNotMounted;
    }

    PRINTF("Verifying boot image...\r\n");

    /* Verify firmware data starting at sector 8 (offset 0x1000) */
    firmwareOffset = 0;
    sector = BOOT_HEADER_SECTORS;

    while (firmwareOffset < size)
    {
        uint32_t chunkSize = size - firmwareOffset;
        if (chunkSize > SD_BOOT_SECTOR_SIZE)
            chunkSize = SD_BOOT_SECTOR_SIZE;

        /* Read sector */
        status = SD_ReadBlocks(&g_sd, s_sectorBuffer, sector, 1);
        if (status != kStatus_Success)
        {
            PRINTF("Read failed at sector %u: %d\r\n", sector, status);
            return kSDBootWriter_ReadError;
        }

        /* Compare */
        if (memcmp(s_sectorBuffer, &firmware[firmwareOffset], chunkSize) != 0)
        {
            PRINTF("Verify mismatch at sector %u (offset 0x%08X)\r\n",
                   sector, firmwareOffset);
            errors++;

            /* Show first mismatch */
            for (uint32_t i = 0; i < chunkSize; i++)
            {
                if (s_sectorBuffer[i] != firmware[firmwareOffset + i])
                {
                    PRINTF("  Byte %u: read 0x%02X, expected 0x%02X\r\n",
                           i, s_sectorBuffer[i], firmware[firmwareOffset + i]);
                    break;
                }
            }
        }

        firmwareOffset += chunkSize;
        sector++;
    }

    if (errors > 0)
    {
        PRINTF("Verification failed: %u sector errors\r\n", errors);
        return kSDBootWriter_VerifyError;
    }

    PRINTF("Verification passed\r\n");
    return kSDBootWriter_Success;
}

sd_boot_writer_result_t SDBootWriter_Erase(uint32_t size)
{
    status_t status;
    uint32_t totalSectors;
    uint32_t imageSize;

    if (!SDManager_IsCardReady())
    {
        return kSDBootWriter_CardNotMounted;
    }

    /* Calculate sectors to erase */
    imageSize = SD_BOOT_APP_OFFSET + size;
    totalSectors = (imageSize + SD_BOOT_SECTOR_SIZE - 1) / SD_BOOT_SECTOR_SIZE;

    PRINTF("Erasing %u sectors...\r\n", totalSectors);

    /* Erase sectors */
    status = SD_EraseBlocks(&g_sd, 0, totalSectors);
    if (status != kStatus_Success)
    {
        PRINTF("Erase failed: %d\r\n", status);
        return kSDBootWriter_WriteError;
    }

    /* Wait for erase to complete */
    status = SD_PollingCardStatusBusy(&g_sd, 30000);  /* Erase can take a while */
    if (status != kStatus_Success)
    {
        PRINTF("Erase timeout\r\n");
        return kSDBootWriter_WriteError;
    }

    PRINTF("Erase complete\r\n");
    return kSDBootWriter_Success;
}
