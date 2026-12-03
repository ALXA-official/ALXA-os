/*
 * fatfs.h - inspect and create FAT16 volumes on a block device, without mkfs.
 *
 * The first-run setup offers to prepare a data disk so accounts and files
 * survive a reboot. There is no mkfs in this OS, so the empty-volume case is
 * written here: boot sector, two FATs and an empty root directory.
 *
 * Original code, MIT licensed.
 */
#ifndef MG_FATFS_H
#define MG_FATFS_H

#include <stddef.h>

/* Size of a block device or image in bytes, or -1. */
long long fatfs_size(const char *path);

/* 1 when PATH starts with a FAT boot sector. */
int fatfs_is_fat(const char *path);

/* 1 when PATH carries an MBR with at least one non-empty partition entry. */
int fatfs_is_partitioned(const char *path);

/* 1 when PATH already holds something we must not overwrite: a partition table,
 * a FAT volume, or an ext2/3/4 filesystem. Only a blank disk is offered to the
 * first-run setup as a place for /data. */
int fatfs_looks_used(const char *path);

/* Write an empty FAT16 volume over the whole of PATH (a block device or an
 * image file). Destroys its contents. Returns 0 on success, or -1 with a
 * human-readable reason in err. */
int fatfs_format_fat16(const char *path, char *err, size_t errn);

/* 1 when /data is a separate, writable mount, i.e. files will be kept. */
int fatfs_data_ready(void);

/* Size of the mounted data volume in bytes (0 when unknown). */
long long fatfs_data_bytes(void);

#endif
