/* Our configuration of FatFs R0.16. Values not explained here are the plain defaults of the module.
   The same file is used on the Mac and on the device: the storage tests then exercise the shipped code. */
#ifndef RECORDER_FFCONF_H
#define RECORDER_FFCONF_H

#include <stddef.h>  /* ff.h of this version uses size_t without including it */

#define FFCONF_DEF 80386

/* The USB stack also links ESP-IDF's FatFs, with a different configuration. */
#define f_close recorder_f_close
#define f_closedir recorder_f_closedir
#define f_expand recorder_f_expand
#define f_getfree recorder_f_getfree
#define f_lseek recorder_f_lseek
#define f_mkdir recorder_f_mkdir
#define f_mount recorder_f_mount
#define f_open recorder_f_open
#define f_opendir recorder_f_opendir
#define f_read recorder_f_read
#define f_readdir recorder_f_readdir
#define f_rename recorder_f_rename
#define f_stat recorder_f_stat
#define f_sync recorder_f_sync
#define f_truncate recorder_f_truncate
#define f_unlink recorder_f_unlink
#define f_write recorder_f_write
#define ff_oem2uni recorder_ff_oem2uni
#define ff_uni2oem recorder_ff_uni2oem
#define ff_wtoupper recorder_ff_wtoupper
#define get_fattime recorder_get_fattime

#define FF_FS_READONLY 0
#define FF_FS_MINIMIZE 0
#define FF_USE_FIND 0
#define FF_USE_MKFS 0      /* the firmware can never format a card (spec 4.6) */
#define FF_USE_FASTSEEK 0
#define FF_USE_EXPAND 1    /* one contiguous file: the journal */
#define FF_USE_CHMOD 0
#define FF_USE_LABEL 0
#define FF_USE_FORWARD 0
#define FF_USE_STRFUNC 0
#define FF_PRINT_LLI 0
#define FF_PRINT_FLOAT 0
#define FF_STRF_ENCODE 3

#define FF_CODE_PAGE 437
#define FF_USE_LFN 1       /* static name buffer: no allocation while recording; our lock protects it */
#define FF_MAX_LFN 255
#define FF_LFN_UNICODE 2   /* UTF-8 */
#define FF_LFN_BUF 255
#define FF_SFN_BUF 12
#define FF_FS_RPATH 0
#define FF_PATH_DEPTH 10

#define FF_VOLUMES 1
#define FF_STR_VOLUME_ID 0
#define FF_MULTI_PARTITION 0
#define FF_MIN_SS 512
#define FF_MAX_SS 512
#define FF_LBA64 0
#define FF_MIN_GPT 0x10000000
#define FF_USE_TRIM 0

#define FF_FS_TINY 0
#define FF_FS_EXFAT 0      /* not FAT32 means "Insert SD card" */
#define FF_FS_NORTC 0
#define FF_NORTC_MON 1
#define FF_NORTC_MDAY 1
#define FF_NORTC_YEAR 2025
#define FF_FS_CRTIME 0
#define FF_FS_NOFSINFO 0
#define FF_FS_LOCK 0
#define FF_FS_REENTRANT 0  /* services/library.cpp holds one lock around every call */
#define FF_FS_TIMEOUT 0
#define FF_USE_DYN_BUFFER 0

#endif
