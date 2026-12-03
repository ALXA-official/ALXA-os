#!/usr/bin/env python3
"""Build magnesium-os-v.A2.img: a bootable raw disk image, not just an ISO.

The ISO is a live disc: the kernel and initramfs are unpacked into memory and
nothing is ever written back. This script produces a real hard disk instead -
an MBR partition table, an EFI system partition holding the bootloader, kernel
and the whole OS, and a second partition for user data - so the image can be
attached to a virtual machine as its disk (or written to a USB stick / an
internal drive) and the system can keep files across reboots.

Layout (512-byte sectors):

    sector 0        MBR + Limine BIOS stage 1 (written by `limine bios-install`)
    sector 1..2047  gap holding the Limine BIOS stage 2 (~216 KiB)
    sector 2048     partition 1, FAT16, boot flag, type 0x0E: /EFI/BOOT/BOOTX64.EFI,
                    /boot/{bzImage,initramfs.gz,limine.conf} and the OS files
                    (init, programs, sbin, share) exactly as on the ISO
    sector 2048+N   partition 2, FAT16, type 0x0E: empty data volume for /data

Both BIOS and UEFI machines can start it: UEFI runs /EFI/BOOT/BOOTX64.EFI from
the FAT partition, BIOS runs the Limine stage 1+2 written into the gap. Limine
finds its configuration on the boot partition.

No root, no mkfs, no mtools: the FAT16 volumes are written by tools/mkfat.py and
the partition table by hand. The only external piece is the Limine host tool,
which is compiled from the pinned source tarball (the same one make-iso.py uses).

    python3 make-img.py                       # ./bzImage + ./initramfs.gz + ./rootfs
    python3 make-img.py -k bzImage -i initramfs.gz -r rootfs -o magnesium-os-v.A2.img
"""

import argparse
import hashlib
import os
import subprocess
import sys
import tarfile
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "tools"))

import mkfat                                             # noqa: E402

# Kept in step with make-iso.py by hand: the image and the ISO must boot the
# same kernel with the same Limine build.
LIMINE_COMMIT = "aad3edd370955449717a334f0289dee10e2c5f01"  # limine v8.x-binary
LIMINE_URL = "https://codeload.github.com/limine-bootloader/limine/tar.gz/" + LIMINE_COMMIT
KERNEL_CMDLINE = "console=ttyS0 console=tty0"

SECTOR = 512
ALIGN_SECTORS = 2048                      # 1 MiB alignment, the usual convention
BOOT_SECTORS = 24 << 20 >> 9               # 24 MiB EFI/OS partition
DATA_SECTORS = 20 << 20 >> 9               # 20 MiB data partition
PT_FAT16_LBA = 0x0E

LIMINE_SRC = ["limine.c", "limine.h", "limine-bios-hdd.h"]
LIMINE_BINS = ["limine-bios.sys", "BOOTX64.EFI"]


def fetch_limine_src(cache_dir):
    """Return a directory with the Limine source files and bootloader binaries."""
    need = LIMINE_SRC + LIMINE_BINS
    if all(os.path.exists(os.path.join(cache_dir, f)) for f in need):
        return cache_dir
    os.makedirs(cache_dir, exist_ok=True)
    print("Downloading Limine %s ..." % LIMINE_COMMIT[:12])
    data = urllib.request.urlopen(LIMINE_URL, timeout=120).read()
    import io
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as tar:
        for name in need:
            m = [x for x in tar.getmembers() if x.isfile() and os.path.basename(x.name) == name]
            if len(m) != 1:
                sys.exit("error: expected one '%s' in the Limine archive, found %d" % (name, len(m)))
            with tar.extractfile(m[0]) as src:
                with open(os.path.join(cache_dir, name), "wb") as dst:
                    dst.write(src.read())
    return cache_dir


def build_limine_tool(cache_dir):
    """Compile the Limine host tool (bios-install) for this machine."""
    exe = os.path.join(cache_dir, "limine-tool")
    src = os.path.join(cache_dir, "limine.c")
    if os.path.exists(exe) and os.path.getmtime(exe) > os.path.getmtime(src):
        return exe
    print("Compiling the Limine host tool ...")
    cmd = ["cc", "-O2", "-D_FILE_OFFSET_BITS=64", "-o", exe, src]
    res = subprocess.run(cmd, cwd=cache_dir, capture_output=True, text=True)
    if res.returncode != 0:
        sys.exit("error: could not compile limine.c:\n" + res.stderr[-2000:])
    return exe


def mbr_partition(slot, bootable, ptype, start, count):
    ent = bytearray(16)
    ent[0] = 0x80 if bootable else 0x00
    ent[1:4] = bytes([0xFE, 0xFF, 0xFF])      # CHS start (unused with LBA)
    ent[4] = ptype
    ent[5:8] = bytes([0xFE, 0xFF, 0xFF])      # CHS end
    ent[8:12] = start.to_bytes(4, "little")
    ent[12:16] = count.to_bytes(4, "little")
    return slot, ent


def make_mbr(p1_start, p1_count, p2_start, p2_count, disk_id=0x4D474F53):
    mbr = bytearray(SECTOR)
    mbr[440:444] = disk_id.to_bytes(4, "little")
    for slot, ent in (mbr_partition(0, True, PT_FAT16_LBA, p1_start, p1_count),
                      mbr_partition(1, False, PT_FAT16_LBA, p2_start, p2_count)):
        off = 446 + slot * 16
        mbr[off:off + 16] = ent
    mbr[510:512] = b"\x55\xAA"
    return bytes(mbr)


def limine_conf():
    return ("timeout: 3\n\n"
            "/Magnesium OS v.A2\n"
            "    protocol: linux\n"
            "    path: boot():/boot/bzImage\n"
            "    cmdline: %s\n"
            "    module_path: boot():/boot/initramfs.gz\n" % KERNEL_CMDLINE)


def boot_tree(rootfs_dir, kernel, initrd, limine_dir):
    """Files for the boot partition: bootloader, kernel, initrd and the OS."""
    conf = limine_conf().encode()
    tree = {
        "EFI": {"BOOT": {"BOOTX64.EFI": read(limine_dir, "BOOTX64.EFI")}},
        "boot": {
            "limine.conf": conf,
            "limine-bios.sys": read(limine_dir, "limine-bios.sys"),
            "bzImage": open(kernel, "rb").read(),
            "initramfs.gz": open(initrd, "rb").read(),
        },
        # Limine looks in /boot/limine.conf first and falls back to /limine.conf.
        "limine.conf": conf,
    }
    for name, value in mkfat.tree_from_dir(rootfs_dir).items():
        tree[name] = value
    return tree


def read(directory, name):
    with open(os.path.join(directory, name), "rb") as f:
        return f.read()


DATA_README = b"""Magnesium OS data partition

The system mounts this partition on /data when it boots, and keeps accounts,
settings and user files there, so they survive a reboot. Everything else lives
on the boot partition, which can be replaced by a new image without losing your
files here.
"""


def build_image(kernel, initrd, rootfs_dir, limine_dir, out):
    tool = build_limine_tool(limine_dir)

    p1_start = ALIGN_SECTORS
    p2_start = p1_start + BOOT_SECTORS
    total_sectors = p2_start + DATA_SECTORS
    size = total_sectors * SECTOR

    print("Packing partition 1 (%d MiB) ..." % (BOOT_SECTORS * SECTOR >> 20))
    p1 = mkfat.build_fat16(boot_tree(rootfs_dir, kernel, initrd, limine_dir),
                           BOOT_SECTORS * SECTOR, label="MAGNESIUM",
                           hidden_sectors=p1_start)
    print("Packing partition 2 (%d MiB) ..." % (DATA_SECTORS * SECTOR >> 20))
    p2 = mkfat.build_fat16({"README.TXT": DATA_README}, DATA_SECTORS * SECTOR,
                           label="MGDATA", hidden_sectors=p2_start)

    img = bytearray(size)
    img[0:SECTOR] = make_mbr(p1_start, BOOT_SECTORS, p2_start, DATA_SECTORS)
    img[p1_start * SECTOR:(p1_start + BOOT_SECTORS) * SECTOR] = p1
    img[p2_start * SECTOR:(p2_start + DATA_SECTORS) * SECTOR] = p2

    with open(out, "wb") as f:
        f.write(img)

    # Write the BIOS stage 1 + stage 2 into the MBR gap. Limine refuses to touch
    # a device it cannot identify, so check the exit status carefully.
    print("Installing the Limine BIOS bootloader ...")
    res = subprocess.run([tool, "bios-install", out, "--quiet"],
                         capture_output=True, text=True)
    if res.returncode != 0:
        sys.exit("error: limine bios-install failed:\n" + (res.stderr or res.stdout)[-2000:])

    check(out, p1_start, BOOT_SECTORS, p2_start, DATA_SECTORS)
    return size


def check(path, p1_start, p1_count, p2_start, p2_count):
    """Re-read what was written and complain loudly if it is not sane."""
    with open(path, "rb") as f:
        blob = f.read()
    assert len(blob) == (p2_start + p2_count) * SECTOR, "image size"
    mbr = blob[:SECTOR]
    assert mbr[510:512] == b"\x55\xAA", "MBR signature"
    for slot, want in ((0, (p1_start, p1_count)), (1, (p2_start, p2_count))):
        ent = mbr[446 + slot * 16:446 + slot * 16 + 16]
        start = int.from_bytes(ent[8:12], "little")
        count = int.from_bytes(ent[12:16], "little")
        assert (start, count) == want, "partition %d table entry" % (slot + 1)
        assert ent[4] == PT_FAT16_LBA, "partition %d type" % (slot + 1)
        bs = blob[start * SECTOR:start * SECTOR + SECTOR]
        assert bs[510:512] == b"\x55\xAA", "partition %d boot sector" % (slot + 1)
        assert bs[54:62] == b"FAT16   ", "partition %d filesystem" % (slot + 1)
        hidden = int.from_bytes(bs[28:32], "little")
        assert hidden == start, "partition %d hidden sectors" % (slot + 1)
    assert mbr[446] == 0x80, "boot flag on partition 1"
    # The Limine stage 2 must have landed in the post-MBR gap.
    gap = blob[SECTOR:p1_start * SECTOR]
    assert gap.strip(b"\x00"), "Limine stage 2 missing from the MBR gap"
    print("Checks passed: MBR, two FAT16 partitions, bootloader in the gap.")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("-k", "--kernel", default=os.path.join(HERE, "bzImage"))
    ap.add_argument("-i", "--initrd", default=os.path.join(HERE, "initramfs.gz"))
    ap.add_argument("-r", "--rootfs", default=os.path.join(HERE, "rootfs"),
                    help="directory with init, programs/, sbin/, share/")
    ap.add_argument("-o", "--out", default=os.path.join(HERE, "magnesium-os-v.A2.img"))
    ap.add_argument("--limine-cache", default=os.path.join(HERE, "build", "limine"))
    args = ap.parse_args()

    for path in (args.kernel, args.initrd):
        if not os.path.exists(path):
            sys.exit("error: %s not found; run build.sh first" % path)
    if not os.path.isdir(args.rootfs):
        sys.exit("error: %s not found; run build.sh first" % args.rootfs)

    limine_dir = fetch_limine_src(args.limine_cache)
    size = build_image(args.kernel, args.initrd, args.rootfs, limine_dir, args.out)

    digest = hashlib.sha256(open(args.out, "rb").read()).hexdigest()
    print("Wrote %s (%d bytes, %.1f MiB, sha256 %s)"
          % (args.out, size, size / (1 << 20), digest[:16]))


if __name__ == "__main__":
    main()
