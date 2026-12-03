/*
 * fatfs-test.c - host test for the FAT16 formatter used by the first-run setup.
 *
 * Build and run (no root needed):
 *     gcc -O2 -I. -o /tmp/fatfs-test tests/fatfs-test.c fatfs.c
 *     /tmp/fatfs-test
 */
#include "fatfs.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;

static void check(const char *what, long got, long want) {
    if (got != want) {
        printf("FAIL %-40s got %ld want %ld\n", what, got, want);
        failures++;
    } else {
        printf("ok   %-40s %ld\n", what, got);
    }
}

int main(void) {
    const char *path = "/tmp/mg-fatfs-test.img";
    long long size = 20LL << 20;

    /* A blank disk: zeroes, no partition table, no filesystem. */
    int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0644);
    if (fd < 0) { perror("open"); return 1; }
    if (ftruncate(fd, size) != 0) { perror("ftruncate"); return 1; }
    close(fd);

    check("blank disk looks unused", fatfs_looks_used(path), 0);
    check("blank disk is not FAT", fatfs_is_fat(path), 0);
    check("reported size", (long)(fatfs_size(path) >> 20), 20);

    char err[160] = "";
    if (fatfs_format_fat16(path, err, sizeof err) != 0) {
        printf("FAIL format: %s\n", err);
        return 1;
    }
    printf("ok   formatted 20 MB blank disk\n");

    check("formatted volume is FAT", fatfs_is_fat(path), 1);
    check("formatted volume looks used", fatfs_looks_used(path), 1);

    /* Check the boot sector fields the kernel and the bootloader rely on. */
    unsigned char bs[512];
    fd = open(path, O_RDONLY);
    if (fd < 0 || read(fd, bs, sizeof bs) != (ssize_t)sizeof bs) { perror("read"); return 1; }
    close(fd);

    check("signature", bs[510] == 0x55 && bs[511] == 0xAA, 1);
    check("bytes per sector", bs[11] | (bs[12] << 8), 512);
    check("sectors per cluster", bs[13], 8);
    check("reserved sectors", bs[14] | (bs[15] << 8), 1);
    check("number of FATs", bs[16], 2);
    check("root entries", bs[17] | (bs[18] << 8), 512);
    check("media descriptor", bs[21], 0xF8);
    check("filesystem type", strcmp((const char *)bs + 54, "FAT16   "), 0);

    unsigned total = bs[19] | (bs[20] << 8);
    if (total == 0) total = bs[32] | (bs[33] << 8) | (bs[34] << 16) | ((unsigned)bs[35] << 24);
    check("total sectors", (long)total, (long)(size / 512));

    unsigned fat_sects = bs[22] | (bs[23] << 8);
    unsigned root_sects = 512 * 32 / 512;
    unsigned clusters = (total - 1 - 2 * fat_sects - root_sects) / 8;
    if (clusters < 4085 || clusters > 65524) {
        printf("FAIL cluster count out of FAT16 range: %u\n", clusters);
        failures++;
    } else {
        printf("ok   cluster count in range              %u\n", clusters);
    }
    if ((clusters + 2) * 2 > fat_sects * 512) {
        printf("FAIL FAT too small for %u clusters\n", clusters);
        failures++;
    } else {
        printf("ok   FAT large enough                    %u sectors\n", fat_sects);
    }

    /* Both FATs must start with the media byte and the end-of-chain marker. */
    for (unsigned i = 0; i < 2; i++) {
        unsigned char fat[4];
        off_t off = (off_t)(1 + i * fat_sects) * 512;
        fd = open(path, O_RDONLY);
        if (fd < 0 || pread(fd, fat, 4, off) != 4) { perror("pread"); return 1; }
        close(fd);
        char label[48];
        snprintf(label, sizeof label, "FAT %u entry 0", i);
        check(label, fat[0] | (fat[1] << 8), 0xFFF8);
        snprintf(label, sizeof label, "FAT %u entry 1", i);
        check(label, fat[2] | (fat[3] << 8), 0xFFFF);
    }

    /* A device that is too small must be refused, not corrupted. */
    const char *small = "/tmp/mg-fatfs-small.img";
    fd = open(small, O_CREAT | O_TRUNC | O_WRONLY, 0644);
    if (fd >= 0) { ftruncate(fd, 1 << 20); close(fd); }
    check("tiny disk refused", fatfs_format_fat16(small, err, sizeof err), -1);
    printf("     reason: %s\n", err);
    check("tiny disk left alone", fatfs_looks_used(small), 0);
    unlink(small);

    unlink(path);
    printf("\n%s\n", failures ? "FAILURES" : "all checks passed");
    return failures ? 1 : 0;
}
