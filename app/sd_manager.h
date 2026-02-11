/*
 * SD Card Manager for MIMXRT1060-EVK
 * Handles automatic mount/unmount on card insert/removal
 */

#ifndef _SD_MANAGER_H_
#define _SD_MANAGER_H_

#include <stdbool.h>
#include <stdint.h>
#include "ff.h"

/*******************************************************************************
 * Definitions
 ******************************************************************************/

/* SD card states */
typedef enum {
    kSDManager_StateNoCard = 0,    /* No card inserted */
    kSDManager_StateCardInserted,  /* Card inserted but not mounted */
    kSDManager_StateMounted,       /* Card mounted and ready */
    kSDManager_StateError,         /* Error state */
} sd_manager_state_t;

/* SD card info structure */
typedef struct {
    sd_manager_state_t state;
    uint64_t totalSizeBytes;
    uint64_t freeSizeBytes;
    char volumeLabel[12];
    bool isExFAT;
} sd_manager_info_t;

/*******************************************************************************
 * API
 ******************************************************************************/

#if defined(__cplusplus)
extern "C" {
#endif

/*!
 * @brief Initialize the SD card manager
 * Sets up card detect interrupt and prepares for automatic mount/unmount
 */
void SDManager_Init(void);

/*!
 * @brief Process SD card events (call from main loop)
 * Handles deferred mount/unmount operations
 */
void SDManager_Task(void);

/*!
 * @brief Get current SD card state
 * @return Current state of SD card manager
 */
sd_manager_state_t SDManager_GetState(void);

/*!
 * @brief Get SD card info
 * @param info Pointer to info structure to fill
 * @return true if card is mounted and info is valid
 */
bool SDManager_GetInfo(sd_manager_info_t *info);

/*!
 * @brief Check if SD card is mounted and ready for use
 * @return true if card is mounted
 */
bool SDManager_IsMounted(void);

/*!
 * @brief Check if SD card is initialized for raw access
 * @return true if card hardware is ready (doesn't require FATFS mount)
 */
bool SDManager_IsCardReady(void);

/*!
 * @brief Get pointer to FATFS filesystem object
 * @return Pointer to filesystem object, or NULL if not mounted
 */
FATFS *SDManager_GetFilesystem(void);

/*!
 * @brief Force remount of SD card
 * Useful after write operations to ensure data is flushed
 * @return true if remount successful
 */
bool SDManager_Remount(void);

/*!
 * @brief Manually unmount SD card (for safe removal)
 */
void SDManager_Unmount(void);

/*!
 * @brief Unmount FATFS only (keep card ready for raw access)
 * Use before writing raw sectors, then call Remount to restore filesystem
 */
void SDManager_UnmountFS(void);

/*!
 * @brief Print SD card status to debug console
 */
void SDManager_PrintStatus(void);

#if defined(__cplusplus)
}
#endif

#endif /* _SD_MANAGER_H_ */
