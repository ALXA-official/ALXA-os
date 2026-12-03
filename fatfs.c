/*
 * fatfs.c - inspect and create FAT16 volumes on a block device, without mkfs.
 *
 * Only the empty-volume case is implemented: a boot sector, two FATs and an
 * empty fixed root directory. That is all the first-run setup needs to turn a
 * blank disk into a place to keep /data. The geometry matches tools/mkfat.py,
 * which builds the disk image at packaging time.
 *
 * Original code, MIT licensed.
 */
#define _GNU_SOURCE
#include "fatfs.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define SEC 512u

static void put16(unsigned char *p, unsigned v) {
    p[0] = v & 255;
    p[1] = (v >> 8) & 255;
}

static void put32(unsigned char *p, unsigned v) {
    p[0] = v & 255;
    p[1] = (v >> 8) & 255;
    p[2] = (v >> 16) & 255;
    p[3] = (v >> 24) & 255;
}

long long fatfs_size(const char *path) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    off_t end = lseek(fd, 0, SEEK_END);
    if (end < 0) {
        struct stat st;
        end = (fstat(fd, &st) == 0) ? (off_t)st.st_size : -1;
    }
    close(fd);
    return (long long)end;
}

static int read_first_sector(const char *path, unsigned char *out) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, out, SEC);
    close(fd);
    return n == (ssize_t)SEC ? 0 : -1;
}

int fatfs_is_fat(const char *path) {
    unsigned char b[SEC];
    if (read_first_sector(path, b) != 0) return 0;
    if (b[510] != 0x55 || b[511] != 0xAA) return 0;
    return memcmp(b + 54, "FAT", 3) == 0 || memcmp(b + 82, "FAT32", 5) == 0;
}

int fatfs_is_partitioned(const char *path) {
    unsigned char b[SEC];
    if (read_first_sector(path, b) != 0) return 0;
    if (b[510] != 0x55 || b[511] != 0xAA) return 0;
    for (int i = 0; i < 4; i++) {
        const unsigned char *e = b + 446 + i * 16;
        if (e[0] != 0x00 && e[0] != 0x80) continue;      /* not a boot flag */
        if (e[4] == 0x00) continue;                      /* empty slot */
        unsigned sectors = (unsigned)e[12] | ((unsigned)e[13] << 8) |
                           ((unsigned)e[14] << 16) | ((unsigned)e[15] << 24);
        if (sectors) return 1;
    }
    return 0;
}

int fatfs_looks_used(const char *path) {
    if (fatfs_is_partitioned(path)) return 1;
    if (fatfs_is_fat(path)) return 1;
    /* ext2/3/4 keep their magic at 1024 + 0x38. */
    unsigned char magic[2];
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 1;
    ssize_t n = pread(fd, magic, 2, 1024 + 0x38);
    if (n == 2 && magic[0] == 0x53 && magic[1] == 0xEF) { close(fd); return 1; }
    /* ISO 9660 keeps "CD001" at 32768 + 1. */
    char iso[5];
    n = pread(fd, iso, 5, 32768 + 1);
    close(fd);
    if (n == 5 && memcmp(iso, "CD001", 5) == 0) return 1;
    return 0;
}

int fatfs_data_ready(void) {
    struct stat data, root;
    if (stat("/data", &data) != 0) return 0;
    if (stat("/", &root) != 0) return 0;
    if (data.st_dev == root.st_dev) return 0;            /* same filesystem */
    return access("/data", W_OK) == 0;
}

long long fatfs_data_bytes(void) {
    struct statvfs sv;
    if (statvfs("/data", &sv) != 0) return 0;
    return (long long)sv.f_blocks * (long long)sv.f_frsize;
}

int fatfs_format_fat16(const char *path, char *err, size_t errn) {
    long long bytes = fatfs_size(path);
    if (bytes < (long long)(8 << 20)) {
        snprintf(err, errn, "That disk is too small to be useful (%lld MB).",
                 bytes > 0 ? bytes / (1 << 20) : 0);
        return -1;
    }

    unsigned long total = (unsigned long)(bytes / SEC);
    unsigned reserved = 1, nfats = 2, root_entries = 512;
    unsigned root_sects = root_entries * 32 / SEC;

    /* Pick the smallest cluster size that keeps the cluster count inside the
     * FAT16 window (4085..65524). */
    unsigned spc = 8;
    unsigned long fat_sects = 1, clusters = 0;
    for (; spc <= 128; spc *= 2) {
        unsigned long f = 1;
        for (;;) {
            unsigned long data_sects = total - reserved - nfats * f - root_sects;
            unsigned long c = data_sects / spc;
            unsigned long need = ((c + 2) * 2 + SEC - 1) / SEC;
            if (need <= f) { fat_sects = f; clusters = c; break; }
            f = need;
        }
        if (clusters <= 65524) break;
    }
    if (clusters < 4085) {
        snprintf(err, errn, "That disk is too small for a FAT16 volume.");
        return -1;
    }
    if (clusters > 65524) {
        snprintf(err, errn, "That disk is too big for a FAT16 volume.");
        return -1;
    }

    int fd = open(path, O_RDWR);
    if (fd < 0) {
        snprintf(err, errn, "Cannot open %s: %s.", path, strerror(errno));
        return -1;
    }

    unsigned char bs[SEC];
    memset(bs, 0, sizeof bs);
    bs[0] = 0xEB; bs[1] = 0x3C; bs[2] = 0x90;
    memcpy(bs + 3, "MGOS    ", 8);
    put16(bs + 11, SEC);
    bs[13] = (unsigned char)spc;
    put16(bs + 14, reserved);
    bs[16] = (unsigned char)nfats;
    put16(bs + 17, (unsigned)root_entries);
    if (total < 0x10000) {
        put16(bs + 19, (unsigned)total);
        put32(bs + 32, 0);
    } else {
        put16(bs + 19, 0);
        put32(bs + 32, (unsigned)total);
    }
    bs[21] = 0xF8;                                   /* fixed media */
    put16(bs + 22, (unsigned)fat_sects);
    put16(bs + 24, 32);                              /* sectors per track */
    put16(bs + 26, 64);                              /* heads */
    put32(bs + 28, 0);                               /* hidden sectors */
    bs[36] = 0x80;                                   /* drive number */
    bs[38] = 0x29;                                   /* extended boot sig */
    put32(bs + 39, 0x4D474F53);                      /* volume id */
    memcpy(bs + 43, "MG DATA    ", 11);
    memcpy(bs + 54, "FAT16   ", 8);
    bs[510] = 0x55; bs[511] = 0xAA;

    int failed = 0;
    if (pwrite(fd, bs, SEC, 0) != (ssize_t)SEC) failed = 1;

    /* Two FATs: entry 0 (media) and entry 1 (end of chain), the rest free. */
    unsigned char *fat = calloc(1, (size_t)fat_sects * SEC);
    if (!fat) { close(fd); snprintf(err, errn, "Out of memory."); return -1; }
    put16(fat, 0xFFF8);
    put16(fat + 2, 0xFFFF);
    for (unsigned i = 0; i < nfats && !failed; i++) {
        off_t off = (off_t)(reserved + i * fat_sects) * SEC;
        if (pwrite(fd, fat, (size_t)fat_sects * SEC, off) != (ssize_t)((size_t)fat_sects * SEC))
            failed = 1;
    }
    free(fat);

    /* Empty root directory. */
    size_t root_bytes = (size_t)root_sects * SEC;
    unsigned char *root = calloc(1, root_bytes);
    if (!root) { close(fd); snprintf(err, errn, "Out of memory."); return -1; }
    off_t root_off = (off_t)(reserved + nfats * fat_sects) * SEC;
    if (pwrite(fd, root, root_bytes, root_off) != (ssize_t)root_bytes) failed = 1;
    free(root);

    if (fsync(fd) != 0) failed = 1;
    if (close(fd) != 0) failed = 1;
    if (failed) {
        snprintf(err, errn, "Could not write to %s: %s.", path, strerror(errno));
        return -1;
    }
    return 0;
}
