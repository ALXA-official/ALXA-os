"""Write a FAT16 filesystem image without root, mtools or mkfs.

The disk images are built in a sandbox with no filesystem tools and no root, so
this module lays out a FAT16 volume by hand: boot sector, two FATs, a fixed
root directory and a data area. FAT16 is used because the UEFI specification
allows FAT12/16/32 on the EFI system partition and because it needs no FSInfo
or 32-bit entry handling.

Usage as a module:

    blob = build_fat16({"boot": {"limine.conf": b"..."}, "readme.txt": b"hi"},
                        size_bytes=40 << 20, label="MGOS")

Directories are dicts, files are bytes. Long file names are emitted as VFAT
long-name entries in front of a generated 8.3 short name, so "initramfs.gz"
survives intact.

Run this file directly to self-test against a directory:

    python3 tools/mkfat.py OUT.img 40M SOMEDIR
"""

import os
import struct
import sys

SECTOR = 512
ATTR_VOLUME = 0x08
ATTR_DIR = 0x10
ATTR_ARCHIVE = 0x20

# 8.3 names may only use these characters in the short entry.
_SHORT_OK = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789$%'-_@~`!(){}^#&")


def _stamp():
    """A fixed timestamp (2026-01-01 00:00) so builds are reproducible."""
    date = ((2026 - 1980) << 9) | (1 << 5) | 1
    return 0, date


def _clean_short(name):
    """Upcase and replace characters that are illegal in a short entry."""
    out = []
    for ch in name.upper():
        out.append(ch if ch in _SHORT_OK else "_")
    return "".join(out)


def _split83(name):
    """Return (base, ext) for an 8.3-compatible name, or None if it needs LFN."""
    if name in (".", ".."):
        return None
    if name != name.upper() or name != _clean_short(name):
        return None
    base, dot, ext = name.rpartition(".")
    if not dot:
        base, ext = name, ""
    if not base or len(base) > 8 or len(ext) > 3:
        return None
    if "." in base:
        return None
    return base, ext


def _lfn_needed(name):
    return _split83(name) is None


def _lfn_count(name):
    return (_len_utf16(name) + 12) // 13


def _len_utf16(name):
    return len(name.encode("utf-16-le")) // 2


def _short_name(name, used):
    """Pick a unique 11-byte short name for `name` (LFN entry added if needed)."""
    direct = _split83(name)
    if direct is not None:
        base, ext = direct
        cand = (base.ljust(8) + ext.ljust(3)).encode("ascii")
        if cand not in used:
            used.add(cand)
            return cand, False

    base, dot, ext = name.rpartition(".")
    if not dot:
        base, ext = name, ""
    base = _clean_short(base).replace(" ", "")[:6] or "FILE"
    ext = _clean_short(ext).replace(" ", "")[:3]
    for n in range(1, 1000):
        cand = ("%s~%d" % (base, n)).ljust(8)[:8] + ext.ljust(3)
        cand = cand.encode("ascii")
        if cand not in used:
            used.add(cand)
            return cand, True
    raise RuntimeError("cannot find a free short name for %r" % name)


def _lfn_checksum(short11):
    s = 0
    for b in short11:
        s = (((s & 1) << 7) + (s >> 1) + b) & 0xFF
    return s


def _lfn_entries(name, short11):
    """VFAT long-name entries, in on-disk order (last chunk first)."""
    checksum = _lfn_checksum(short11)
    raw = name.encode("utf-16-le")
    chars = [raw[i:i + 2] for i in range(0, len(raw), 2)]
    chunks = [chars[i:i + 13] for i in range(0, len(chars), 13)]
    out = []
    for i, chunk in enumerate(chunks):
        seq = i + 1
        if i == len(chunks) - 1:
            seq |= 0x40
        pad = chunk + [b"\x00\x00"] + [b"\xff\xff"] * 20
        ent = bytearray(32)
        ent[0] = seq
        ent[1:11] = b"".join(pad[0:5])
        ent[11] = 0x0F
        ent[12] = 0
        ent[13] = checksum
        ent[14:26] = b"".join(pad[5:11])
        ent[26:28] = b"\x00\x00"
        ent[28:32] = b"".join(pad[11:13])
        out.append(bytes(ent))
    out.reverse()
    return out


def _entry(short11, attr, cluster, size):
    t, d = _stamp()
    ent = bytearray(32)
    ent[0:11] = short11
    ent[11] = attr
    ent[12] = 0
    ent[13] = 0
    ent[14:16] = struct.pack("<H", t)          # created time
    ent[16:18] = struct.pack("<H", d)          # created date
    ent[18:20] = struct.pack("<H", d)          # accessed date
    ent[20:22] = b"\x00\x00"                   # high cluster (FAT16: unused)
    ent[22:24] = struct.pack("<H", t)          # written time
    ent[24:26] = struct.pack("<H", d)          # written date
    ent[26:28] = struct.pack("<H", cluster & 0xFFFF)
    ent[28:32] = struct.pack("<I", size)
    return bytes(ent)


class _Layout:
    """Cluster placement and size arithmetic for one volume."""

    def __init__(self, total_sectors, spc, fat_sects, root_sects, reserved, nfats):
        self.total_sectors = total_sectors
        self.spc = spc
        self.fat_sects = fat_sects
        self.root_sects = root_sects
        self.reserved = reserved
        self.nfats = nfats
        self.cluster_bytes = spc * SECTOR
        self.data_sector = reserved + nfats * fat_sects + root_sects
        self.clusters = (total_sectors - self.data_sector) // spc
        self.next_free = 2
        self.chains = []

    def take(self, count):
        if count <= 0:
            return 0
        start = self.next_free
        if start + count - 2 > self.clusters + 1:
            raise RuntimeError("volume full: wanted %d clusters, %d left"
                               % (count, self.clusters + 2 - self.next_free))
        self.next_free += count
        self.chains.append((start, count))
        return start

    def offset(self, cluster):
        return (self.data_sector + (cluster - 2) * self.spc) * SECTOR


def _count_dir_entries(node):
    """Directory slots needed by a directory's contents, including . and .."""
    n = 2
    used = set()
    for name in sorted(node):
        short11, lfn = _short_name(name, used)
        n += _lfn_count(name) if lfn else 0
        n += 1
    return n


def _is_dir(value):
    return isinstance(value, dict)


def build_fat16(tree, size_bytes, label="MGOS", hidden_sectors=0,
                cluster_bytes=4096, root_entries=512):
    """Return a FAT16 volume of exactly size_bytes (a multiple of 512)."""
    total_sectors = size_bytes // SECTOR
    spc = cluster_bytes // SECTOR
    reserved = 1
    nfats = 2
    root_sects = (root_entries * 32) // SECTOR

    fat_sects = 1
    while True:
        data_sects = total_sectors - reserved - nfats * fat_sects - root_sects
        clusters = data_sects // spc
        need = ((clusters + 2) * 2 + SECTOR - 1) // SECTOR
        if need <= fat_sects:
            break
        fat_sects = need
    if clusters < 4085:
        raise RuntimeError("too small for FAT16 (%d clusters); need 4085+" % clusters)
    if clusters > 65524:
        raise RuntimeError("too big for FAT16 (%d clusters)" % clusters)

    lay = _Layout(total_sectors, spc, fat_sects, root_sects, reserved, nfats)

    # Pass 1: place every file and subdirectory, depth first.
    files = []       # (node path, short11, name, data, cluster, size)
    dirs = {}        # path -> (cluster, nclusters)

    def place(node, path, parent_cluster, is_root):
        if not is_root:
            slots = _count_dir_entries(node)
            ncl = (slots * 32 + lay.cluster_bytes - 1) // lay.cluster_bytes
            start = lay.take(ncl)
            dirs[path] = (start, ncl)
        else:
            start = 0
            ncl = 0
        used = set()
        shorts = {}
        for name in sorted(node):
            shorts[name] = _short_name(name, used)
        for name in sorted(node):
            val = node[name]
            child = name if path == "/" else path + "/" + name
            short11, lfn = shorts[name]
            if _is_dir(val):
                place(val, child, start, False)
            else:
                ncl_file = (len(val) + lay.cluster_bytes - 1) // lay.cluster_bytes
                start_file = lay.take(ncl_file)
                files.append((child, short11, name, val, start_file, len(val), lfn))
        # remember this directory's own info for the entry writer
        node_info[path] = (start, ncl, shorts)
        # children's clusters are only known after place(), so patch entries later

    node_info = {}
    place(tree, "/", 0, True)

    # Pass 2: emit the directory data now that every child has a cluster.
    img = bytearray(size_bytes)

    def dir_bytes(path, node, parent_cluster, is_root):
        start = node_info[path][0]
        shorts = node_info[path][2]
        out = bytearray()
        if not is_root:
            out += _entry(b".          ", ATTR_DIR, start, 0)
            out += _entry(b"..         ", ATTR_DIR, parent_cluster, 0)
        for name in sorted(node):
            val = node[name]
            child = name if path == "/" else path + "/" + name
            short11, lfn = shorts[name]
            if lfn:
                out += b"".join(_lfn_entries(name, short11))
            if _is_dir(val):
                cstart = node_info[child][0]
                out += _entry(short11, ATTR_DIR, cstart, 0)
            else:
                rec = next(f for f in files if f[0] == child)
                out += _entry(short11, ATTR_ARCHIVE, rec[4], rec[5])
        return bytes(out)

    def write_tree(path, node, parent_cluster, is_root):
        data = dir_bytes(path, node, parent_cluster, is_root)
        if is_root:
            base = (reserved + nfats * fat_sects) * SECTOR
            img[base:base + len(data)] = data
        else:
            start = node_info[path][0]
            img[lay.offset(start):lay.offset(start) + len(data)] = data
        for name in sorted(node):
            val = node[name]
            child = name if path == "/" else path + "/" + name
            if _is_dir(val):
                write_tree(child, val, node_info[path][0], False)

    write_tree("/", tree, 0, True)

    # File contents.
    for child, short11, name, data, cstart, size, lfn in files:
        if data:
            off = lay.offset(cstart)
            img[off:off + len(data)] = data

    # FATs.
    fat = bytearray((clusters + 2) * 2)
    struct.pack_into("<H", fat, 0, 0xFFF8)
    struct.pack_into("<H", fat, 2, 0xFFFF)
    for start, count in lay.chains:
        for i in range(count):
            nxt = start + i + 1 if i < count - 1 else 0xFFFF
            struct.pack_into("<H", fat, (start + i) * 2, nxt)
    for i in range(nfats):
        base = (reserved + i * fat_sects) * SECTOR
        img[base:base + len(fat)] = fat

    # Boot sector.
    bs = bytearray(SECTOR)
    bs[0:3] = b"\xEB\x3C\x90"
    bs[3:11] = b"MGOS    "
    struct.pack_into("<H", bs, 11, SECTOR)
    bs[13] = spc
    struct.pack_into("<H", bs, 14, reserved)
    bs[16] = nfats
    struct.pack_into("<H", bs, 17, root_entries)
    if total_sectors < 0x10000:
        struct.pack_into("<H", bs, 19, total_sectors)
        struct.pack_into("<I", bs, 32, 0)
    else:
        struct.pack_into("<H", bs, 19, 0)
        struct.pack_into("<I", bs, 32, total_sectors)
    bs[21] = 0xF8
    struct.pack_into("<H", bs, 22, fat_sects)
    struct.pack_into("<H", bs, 24, 32)             # sectors per track
    struct.pack_into("<H", bs, 26, 64)             # heads
    struct.pack_into("<I", bs, 28, hidden_sectors)
    bs[36] = 0x80                                  # drive number
    bs[37] = 0
    bs[38] = 0x29                                  # extended boot signature
    struct.pack_into("<I", bs, 39, 0x4D474F53)     # volume id
    bs[43:54] = label.upper()[:11].ljust(11).encode("ascii")
    bs[54:62] = b"FAT16   "
    bs[510:512] = b"\x55\xAA"
    img[0:SECTOR] = bs
    return bytes(img)


def tree_from_dir(path):
    """Turn a directory on disk into the dict tree build_fat16() expects."""
    out = {}
    for name in sorted(os.listdir(path)):
        full = os.path.join(path, name)
        if os.path.islink(full) or not os.path.exists(full):
            continue
        if os.path.isdir(full):
            out[name] = tree_from_dir(full)
        else:
            with open(full, "rb") as f:
                out[name] = f.read()
    return out


def parse_size(text):
    text = text.strip().upper()
    mult = 1
    if text.endswith("M"):
        mult, text = 1 << 20, text[:-1]
    elif text.endswith("G"):
        mult, text = 1 << 30, text[:-1]
    elif text.endswith("K"):
        mult, text = 1 << 10, text[:-1]
    n = int(text) * mult
    return (n + SECTOR - 1) // SECTOR * SECTOR


if __name__ == "__main__":
    if len(sys.argv) != 4:
        print(__doc__)
        raise SystemExit(2)
    out, size, src = sys.argv[1], parse_size(sys.argv[2]), sys.argv[3]
    blob = build_fat16(tree_from_dir(src), size, label="SELFTEST")
    with open(out, "wb") as f:
        f.write(blob)
    print("wrote %s (%d bytes)" % (out, len(blob)))
