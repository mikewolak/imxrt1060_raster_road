/*
 * FatFs Configuration for MIMXRT1060-EVK
 * Configured with: exFAT, LFN (Unicode/UTF-8)
 */

#ifndef _FFCONF_H_
#define _FFCONF_H_

#define FFCONF_DEF	80286	/* Revision ID */

/*---------------------------------------------------------------------------/
/ MSDK adaptation configuration
/---------------------------------------------------------------------------*/
#define SD_DISK_ENABLE

/*---------------------------------------------------------------------------/
/ Function Configurations
/---------------------------------------------------------------------------*/

#define FF_FS_READONLY	0
/* 0: Read/Write, 1: Read-only */

#define FF_FS_MINIMIZE	0
/* 0: Full function, 1-3: Reduced function levels */

#define FF_USE_FIND		1
/* Enable f_findfirst() and f_findnext() */

#define FF_USE_MKFS		1
/* Enable f_mkfs() */

#define FF_USE_FASTSEEK	1
/* Enable fast seek feature */

#define FF_USE_EXPAND	0
/* Disable f_expand() */

#define FF_USE_CHMOD	0
/* Disable f_chmod() and f_utime() */

#define FF_USE_LABEL	1
/* Enable f_getlabel() and f_setlabel() */

#define FF_USE_FORWARD	0
/* Disable f_forward() */

#define FF_USE_STRFUNC	2
/* Enable string functions with LF-CRLF conversion */
#define FF_PRINT_LLI	0
#define FF_PRINT_FLOAT	0
#define FF_STRF_ENCODE	3  /* UTF-8 */

/*---------------------------------------------------------------------------/
/ Locale and Namespace Configurations
/---------------------------------------------------------------------------*/

#define FF_CODE_PAGE	437
/* OEM code page: 437 = U.S. */

#define FF_USE_LFN		2
/* 0: Disable LFN, 1: Static buffer on BSS, 2: Dynamic on STACK, 3: Dynamic on HEAP */
#define FF_MAX_LFN		255
/* Maximum LFN length (12-255) */

#define FF_LFN_UNICODE	2
/* 0: ANSI/OEM, 1: UTF-16, 2: UTF-8, 3: UTF-32 */

#define FF_LFN_BUF		255
#define FF_SFN_BUF		12
/* Buffer sizes for file name members in FILINFO */

#define FF_FS_RPATH		2
/* 0: Disable relative path, 1: Enable f_chdir()/f_chdrive(), 2: Also f_getcwd() */

/*---------------------------------------------------------------------------/
/ Drive/Volume Configurations
/---------------------------------------------------------------------------*/

#define FF_VOLUMES		1
/* Number of volumes (1-10) */

#define FF_STR_VOLUME_ID	1
#define FF_VOLUME_STRS		"SD"
/* Enable volume ID strings */

#define FF_MULTI_PARTITION	0
/* 0: Single partition per drive, 1: Multiple partitions */

#define FF_MIN_SS		512
#define FF_MAX_SS		512
/* Sector size range (512-4096) */

#define FF_LBA64		1
/* Enable 64-bit LBA for exFAT (required for large drives) */

#define FF_MIN_GPT		0x10000000
/* Minimum sectors to use GPT partitioning */

#define FF_USE_TRIM		0
/* Disable TRIM command */

/*---------------------------------------------------------------------------/
/ System Configurations
/---------------------------------------------------------------------------*/

#define FF_FS_TINY		0
/* 0: Normal, 1: Tiny (reduced buffer) */

#define FF_FS_EXFAT		1
/* Enable exFAT support (requires FF_USE_LFN >= 1 and FF_LBA64 = 1) */

#define FF_FS_NORTC		1
#define FF_NORTC_MON	1
#define FF_NORTC_MDAY	1
#define FF_NORTC_YEAR	2026
/* Disable RTC, use fixed timestamp */

#define FF_FS_NOFSINFO	0
/* Trust FSINFO for free cluster count */

#define FF_FS_LOCK		0
/* Disable file locking */

#define FF_FS_REENTRANT	0
#define FF_FS_TIMEOUT	1000
#define FF_SYNC_t		void*
/* Disable re-entrancy (bare-metal, single-threaded) */

#endif /* _FFCONF_H_ */
