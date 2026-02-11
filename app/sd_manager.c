/*
 * SD Card Manager for MIMXRT1060-EVK
 * Handles automatic mount/unmount on card insert/removal
 */

#include "sd_manager.h"
#include "fsl_sd.h"
#include "fsl_sd_disk.h"
#include "ff.h"
#include "diskio.h"
#include "sdmmc_config.h"
#include "fsl_debug_console.h"
#include <string.h>

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* Drive path for FatFs */
static const TCHAR s_drivePath[] = {SDDISK + '0', ':', '/', '\0'};

/*******************************************************************************
 * Variables
 ******************************************************************************/

/* File system object */
static FATFS s_fileSystem;

/* SD card info */
static sd_manager_info_t s_info;

/* Card detect event flags (set from interrupt context) */
static volatile bool s_cardInsertEvent = false;
static volatile bool s_cardRemoveEvent = false;


/*******************************************************************************
 * Prototypes
 ******************************************************************************/

static void SDManager_CardDetectCallback(bool isInserted, void *userData);
static bool SDManager_DoMount(void);
static void SDManager_DoUnmount(void);

/*******************************************************************************
 * Code
 ******************************************************************************/

/*!
 * @brief Card detect callback (called from interrupt context)
 */
static void SDManager_CardDetectCallback(bool isInserted, void *userData)
{
    (void)userData;

    if (isInserted)
    {
        s_cardInsertEvent = true;
    }
    else
    {
        s_cardRemoveEvent = true;
    }
}

void SDManager_Init(void)
{
    /* Initialize state */
    memset(&s_info, 0, sizeof(s_info));
    s_info.state = kSDManager_StateNoCard;

    /* Configure SD card with card detect callback */
    BOARD_SD_Config(&g_sd, SDManager_CardDetectCallback, BOARD_SDMMC_SD_HOST_IRQ_PRIORITY, NULL);

    /* Initialize SD host */
    if (SD_HostInit(&g_sd) != kStatus_Success)
    {
        PRINTF("SD host init failed\r\n");
        s_info.state = kSDManager_StateError;
        return;
    }

    PRINTF("SD Manager initialized\r\n");

    /* Check if card is already inserted */
    if (BOARD_SDCardGetDetectStatus())
    {
        s_cardInsertEvent = true;
        PRINTF("SD card detected at startup\r\n");
    }
    else
    {
        PRINTF("No SD card detected\r\n");
    }
}

static bool SDManager_DoMount(void)
{
    FRESULT fresult;
    DWORD freeClusters;
    FATFS *fs;

    /* Power on card */
    SD_SetCardPower(&g_sd, false);
    SDK_DelayAtLeastUs(10000, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY); /* 10ms delay */
    SD_SetCardPower(&g_sd, true);
    SDK_DelayAtLeastUs(100000, SDK_DEVICE_MAXIMUM_CPU_CLOCK_FREQUENCY); /* 100ms settle time */

    /* Initialize SD card */
    if (SD_CardInit(&g_sd) != kStatus_Success)
    {
        PRINTF("SD card init failed\r\n");
        s_info.state = kSDManager_StateError;
        return false;
    }

    /* Print card info including timing mode */
    static const char *timingModes[] = {"SDR12", "SDR25", "SDR50", "SDR104", "DDR50"};
    const char *mode = (g_sd.currentTiming < 5) ? timingModes[g_sd.currentTiming] : "Unknown";
    PRINTF("SD card: %uMB, %s mode, %uMHz\r\n",
           (uint32_t)(((uint64_t)g_sd.blockCount * g_sd.blockSize) / (1024 * 1024)),
           mode,
           g_sd.busClock_Hz / 1000000);

    /* Read sector 0 to check for valid filesystem signature before mounting */
    AT_NONCACHEABLE_SECTION_ALIGN_INIT(static uint8_t sectorBuf[512], 32) = {0};
    if (SD_ReadBlocks(&g_sd, sectorBuf, 0, 1) != kStatus_Success)
    {
        PRINTF("Failed to read sector 0, card ready for raw access\r\n");
        return false;
    }

    /* Check for valid MBR (0x55AA at offset 510) or FAT boot sector */
    uint16_t signature = (sectorBuf[511] << 8) | sectorBuf[510];
    if (signature != 0xAA55)
    {
        PRINTF("No valid MBR/boot signature (0x%04X), skipping filesystem\r\n", signature);
        PRINTF("Card ready for raw access\r\n");
        return false;
    }

    /* Try to mount filesystem */
    fresult = f_mount(&s_fileSystem, s_drivePath, 1);
    if (fresult != FR_OK)
    {
        /* Mount failed - unmount to release state, card remains initialized for raw access */
        f_mount(NULL, s_drivePath, 0);
        PRINTF("No filesystem (error %d), card ready for raw access\r\n", fresult);
        return false;
    }

    /* Get volume info */
    fresult = f_getfree(s_drivePath, &freeClusters, &fs);
    if (fresult == FR_OK)
    {
        /* Calculate sizes */
        uint64_t totalClusters = (fs->n_fatent - 2);
        uint64_t clusterSize = (uint64_t)fs->csize * 512;
        s_info.totalSizeBytes = totalClusters * clusterSize;
        s_info.freeSizeBytes = (uint64_t)freeClusters * clusterSize;

        /* Check if exFAT */
        s_info.isExFAT = (fs->fs_type == FS_EXFAT);

        PRINTF("Mounted: %s, Total: %dMB, Free: %dMB\r\n",
               s_info.isExFAT ? "exFAT" : "FAT32",
               (uint32_t)(s_info.totalSizeBytes / (1024 * 1024)),
               (uint32_t)(s_info.freeSizeBytes / (1024 * 1024)));
    }

    /* Get volume label */
    f_getlabel(s_drivePath, s_info.volumeLabel, NULL);

    s_info.state = kSDManager_StateMounted;
    return true;
}

static void SDManager_DoUnmount(void)
{
    if (s_info.state == kSDManager_StateMounted)
    {
        /* Unmount filesystem */
        f_mount(NULL, s_drivePath, 0);
        PRINTF("SD card unmounted\r\n");
    }

    /* Deinitialize SD card */
    SD_Deinit(&g_sd);

    /* Power off card */
    SD_SetCardPower(&g_sd, false);

    /* Reset state */
    memset(&s_info, 0, sizeof(s_info));
    s_info.state = kSDManager_StateNoCard;
}

void SDManager_Task(void)
{
    /* Handle card remove event (higher priority) */
    if (s_cardRemoveEvent)
    {
        s_cardRemoveEvent = false;

        if (s_info.state != kSDManager_StateNoCard)
        {
            PRINTF("SD card removed\r\n");
            SDManager_DoUnmount();
        }
    }

    /* Handle card insert event */
    if (s_cardInsertEvent)
    {
        s_cardInsertEvent = false;

        if (s_info.state == kSDManager_StateNoCard)
        {
            PRINTF("SD card inserted, mounting...\r\n");
            s_info.state = kSDManager_StateCardInserted;

            if (!SDManager_DoMount())
            {
                /* Mount failed - keep card initialized for raw access */
                PRINTF("Filesystem mount failed, card available for raw access\r\n");
                s_info.state = kSDManager_StateCardInserted;
            }
        }
    }
}

sd_manager_state_t SDManager_GetState(void)
{
    return s_info.state;
}

bool SDManager_GetInfo(sd_manager_info_t *info)
{
    if (info == NULL || s_info.state != kSDManager_StateMounted)
    {
        return false;
    }

    memcpy(info, &s_info, sizeof(sd_manager_info_t));
    return true;
}

bool SDManager_IsMounted(void)
{
    return (s_info.state == kSDManager_StateMounted);
}

bool SDManager_IsCardReady(void)
{
    /* Card is ready if it was successfully initialized (mounted or not) */
    return (s_info.state == kSDManager_StateMounted ||
            s_info.state == kSDManager_StateCardInserted);
}

FATFS *SDManager_GetFilesystem(void)
{
    if (s_info.state == kSDManager_StateMounted)
    {
        return &s_fileSystem;
    }
    return NULL;
}

bool SDManager_Remount(void)
{
    SDManager_DoUnmount();
    s_cardInsertEvent = true;  /* Trigger mount on next Task call */
    return true;
}

void SDManager_Unmount(void)
{
    SDManager_DoUnmount();
}

void SDManager_UnmountFS(void)
{
    if (s_info.state == kSDManager_StateMounted)
    {
        /* Unmount filesystem but keep card initialized */
        f_mount(NULL, s_drivePath, 0);
        PRINTF("SD filesystem unmounted (card still ready)\r\n");
        s_info.state = kSDManager_StateCardInserted;
    }
}

void SDManager_PrintStatus(void)
{
    PRINTF("SD Card Status:\r\n");

    switch (s_info.state)
    {
        case kSDManager_StateNoCard:
            PRINTF("  State: No card\r\n");
            break;
        case kSDManager_StateCardInserted:
            PRINTF("  State: Card inserted (mounting...)\r\n");
            break;
        case kSDManager_StateMounted:
            PRINTF("  State: Mounted\r\n");
            PRINTF("  Type: %s\r\n", s_info.isExFAT ? "exFAT" : "FAT32");
            PRINTF("  Label: %s\r\n", s_info.volumeLabel[0] ? s_info.volumeLabel : "(none)");
            PRINTF("  Total: %u MB\r\n", (uint32_t)(s_info.totalSizeBytes / (1024 * 1024)));
            PRINTF("  Free: %u MB\r\n", (uint32_t)(s_info.freeSizeBytes / (1024 * 1024)));
            break;
        case kSDManager_StateError:
            PRINTF("  State: Error\r\n");
            break;
    }
}
