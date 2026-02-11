/*
 * SD Card Boot Image Writer for i.MX RT1060
 *
 * Writes bootable images directly to raw SD card sectors.
 * The boot image format follows the i.MX RT ROM bootloader requirements:
 *   - IVT (Image Vector Table) at offset 0x400
 *   - boot_data structure at offset 0x420
 *   - Application binary at offset 0x1000
 *
 * This allows the RT1060 to boot from SD card when configured for SD boot mode.
 */

#ifndef _SD_BOOT_WRITER_H_
#define _SD_BOOT_WRITER_H_

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Boot image layout constants */
#define SD_BOOT_IVT_OFFSET          0x400   /* IVT starts at byte 1024 */
#define SD_BOOT_BOOTDATA_OFFSET     0x420   /* boot_data at byte 1056 */
#define SD_BOOT_DCD_OFFSET          0x430   /* DCD starts at byte 1072 */
#define SD_BOOT_APP_OFFSET          0x1000  /* App binary at byte 4096 */
#define SD_BOOT_SECTOR_SIZE         512     /* SD card sector size */

/* Boot ROM loads first 4KB of SD card to DTCM before parsing IVT/DCD */
#define SD_BOOT_INITIAL_LOAD_ADDR   0x20000000

/* IVT header magic: tag=0xD1, size=0x2000, version=0x41 */
#define SD_BOOT_IVT_HEADER          0x412000D1

/* Maximum firmware size (limited by SDRAM buffer) */
#define SD_BOOT_MAX_FIRMWARE_SIZE   (16 * 1024 * 1024)  /* 16 MB */

/* Default RAM load address for SD boot (ITCM + app offset)
 * Code is linked to this address, boot ROM copies to this - 0x1000 */
#define SD_BOOT_DEFAULT_LOAD_ADDR   0x00001000

/*
 * IVT (Image Vector Table) structure - 32 bytes
 * Located at SD card offset 0x400
 */
typedef struct {
    uint32_t hdr;           /* Header: 0x412000D1 */
    uint32_t entry;         /* Entry point address (thumb: addr | 1) */
    uint32_t reserved1;     /* Reserved, must be 0 */
    uint32_t dcd;           /* DCD address, 0 if not used */
    uint32_t boot_data;     /* Pointer to boot_data structure */
    uint32_t self;          /* Pointer to IVT (self) */
    uint32_t csf;           /* CSF address, 0 for unsigned */
    uint32_t reserved2;     /* Reserved, must be 0 */
} sd_boot_ivt_t;

/*
 * Boot Data structure - 16 bytes
 * Located at SD card offset 0x420
 */
typedef struct {
    uint32_t start;         /* Boot image start address in RAM */
    uint32_t size;          /* Total image size to copy */
    uint32_t plugin;        /* Plugin flag, 0 for normal app */
    uint32_t placeholder;   /* Placeholder, set to 0xFFFFFFFF */
} sd_boot_data_t;

/*
 * Firmware header sent over network
 */
typedef struct {
    uint32_t magic;         /* Magic number: 0x46574152 ('FWAR') */
    uint32_t size;          /* Firmware binary size in bytes */
    uint32_t entry_offset;  /* Entry point offset from start of binary */
    uint32_t crc32;         /* CRC32 of the firmware binary */
    uint32_t load_addr;     /* RAM load address (0 = use default ITCM) */
    uint32_t flags;         /* Flags (reserved for future use) */
    uint32_t reserved[2];   /* Reserved, must be 0 */
} sd_boot_firmware_header_t;

#define SD_BOOT_FIRMWARE_MAGIC      0x46574152  /* 'FWAR' */

/*
 * Result codes
 */
typedef enum {
    kSDBootWriter_Success = 0,
    kSDBootWriter_NoCard,
    kSDBootWriter_CardNotMounted,
    kSDBootWriter_InvalidSize,
    kSDBootWriter_InvalidHeader,
    kSDBootWriter_CRCMismatch,
    kSDBootWriter_WriteError,
    kSDBootWriter_ReadError,
    kSDBootWriter_VerifyError,
} sd_boot_writer_result_t;

/*!
 * @brief Initialize the SD boot writer
 * Must be called after SD card is mounted
 */
void SDBootWriter_Init(void);

/*!
 * @brief Write a firmware image to SD card as bootable image
 *
 * @param firmware      Pointer to firmware binary data
 * @param size          Size of firmware in bytes
 * @param entry_offset  Offset of entry point from start of firmware
 * @param load_addr     RAM address to load firmware (0 = default ITCM)
 * @return Result code
 */
sd_boot_writer_result_t SDBootWriter_Write(
    const uint8_t *firmware,
    uint32_t size,
    uint32_t entry_offset,
    uint32_t load_addr);

/*!
 * @brief Verify the boot image on SD card matches the firmware
 *
 * @param firmware      Pointer to firmware binary data
 * @param size          Size of firmware in bytes
 * @return Result code
 */
sd_boot_writer_result_t SDBootWriter_Verify(
    const uint8_t *firmware,
    uint32_t size);

/*!
 * @brief Calculate CRC32 of data
 *
 * @param data  Pointer to data
 * @param len   Length in bytes
 * @return CRC32 value
 */
uint32_t SDBootWriter_CRC32(const uint8_t *data, uint32_t len);

/*!
 * @brief Erase the boot image area on SD card
 *
 * @param size  Size of area to erase (rounded up to sector boundary)
 * @return Result code
 */
sd_boot_writer_result_t SDBootWriter_Erase(uint32_t size);

#ifdef __cplusplus
}
#endif

#endif /* _SD_BOOT_WRITER_H_ */
