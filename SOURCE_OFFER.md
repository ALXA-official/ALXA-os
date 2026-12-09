Magnesium OS — corresponding source and written offers
======================================================

This document is the written offer of source code that accompanies every binary
distribution of Magnesium OS (the `magnesium-os-*.iso` and `disk.img` files on the
GitHub releases page). It is written to satisfy:

  * GNU GPL version 2, section 3(b), for the Linux kernel shipped as `bzImage`;
  * GNU LGPL version 2.1, section 6, for the glibc and libxcrypt code linked
    statically into `init`;
  * BSD-2-Clause clause 1/2, for the redistributed Limine bootloader binaries
    (notices, not source, are required there — see NOTICE).


1. What is in a release
-----------------------
Every release publishes four files:

  magnesium-os-<version>.iso        bootable image: Limine + kernel + initramfs
  disk.img                          optional empty data disk
  magnesium-os-<version>-notices.tar.gz
                                    LICENSE, NOTICE, this file and LICENSES/
  magnesium-os-<version>-source.tar.gz
                                    complete source of the userspace, the exact
                                    kernel configuration (kernel.config), the
                                    build recipes and the icon/font generators

The ISO itself also contains these notices at `/licenses/` (NOTICE, SOURCE_OFFER,
LICENSE, all license texts, build.sh, make-iso.py), so the compliance information
travels with the medium even if it is copied off the releases page.


2. Corresponding source for Magnesium OS itself
-----------------------------------------------
All of it is MIT licensed and is published at
https://github.com/ALXA-official/ALXA-os (tag `v.A4` for this release) and in the
`-source.tar.gz` asset. That is the complete and exact source used to build the
`init` program, the shell, the desktop and every other userspace file in the ISO.
Rebuilding it needs only a host `gcc` and the recipes included in the tarball:

    ./build.sh                                  # kernel config + bzImage + initramfs.gz
    pip install pycdlib && python3 make-iso.py  # ISO

`build.sh` is deterministic in its inputs: it pins the kernel version
(`KERNEL_VERSION=6.12.1` by default), writes `kernel.config` next to the build,
and fails if any required option is missing.


3. Corresponding source for the Linux kernel (GPL-2.0)
-----------------------------------------------------
The kernel shipped in the ISO is an **unmodified** Linux 6.12.1 tree from
kernel.org, configured by `kernel.config` in this repository and compiled by
`build.sh`. We did not patch the kernel.

Obtaining it:

  * Upstream release tarball (exact version, byte-identical to the tree we built):
    https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.12.1.tar.xz
  * Our configuration and build recipe: `kernel.config`, `build.sh` (in this
    repository and in `-source.tar.gz`).
  * Or by git: `git clone --depth 1 --branch v6.12.1 https://github.com/torvalds/linux`

Written offer: if you cannot obtain the above by any of those routes, contact us
at https://github.com/ALXA-official/ALXA-os/issues and we will send you the
complete corresponding source of the kernel as built, on physical media or by
download, for a period of three years from the date this release was published.

No loadable kernel modules are distributed: the kernel is built without
CONFIG_MODULES.


4. LGPL-2.1 libraries statically linked into `init` (glibc, libxcrypt)
---------------------------------------------------------------------
`init` (also installed as `/sbin/passwd` and `/sbin/mg-auth`) is linked with
`-static -lcrypt -lm`, so glibc and libxcrypt object code is present in the ISO.

  * Complete source of the program itself is published (section 2), which is
    everything needed to relink `init` against a modified C library.
  * On request we will additionally supply the object files (`.o`) produced when
    linking `init`, and the exact source of the glibc and libxcrypt versions used
    by the build (the same versions as in the Ubuntu build image recorded in the
    CI log for this release), so that the program can be relinked with a modified
    library. This offer is valid for three years from the release date.

You can also avoid static linking entirely: run `build.sh` on any machine with
glibc/libxcrypt development files and a shared build if you prefer dynamic
linking.


5. Limine bootloader (BSD-2-Clause)
-----------------------------------
`limine-bios.sys`, `limine-bios-cd.bin`, `limine-uefi-cd.bin` and `BOOTX64.EFI`
are redistributed unmodified, built by the Limine project at commit
aad3edd370955449717a334f0289dee10e2c5f01 of the `v8.x-binary` branch:

    https://github.com/limine-bootloader/limine/tree/aad3edd370955449717a334f0289dee10e2c5f01
    (prebuilt binaries from codeload.github.com/limine-bootloader/limine/tar.gz/<commit>)

Their copyright notice and license text are reproduced in NOTICE and
LICENSES/BSD-2-Clause-Limine.txt, and inside the ISO at /licenses/. No Limine
source is modified, so only the notice obligation applies.


6. Icons (ISC) and bundled fonts
--------------------------------
The PNG icons in `/share/icons` are generated by `tools/make-icons.js` from
Lucide 0.460.0 glyphs; Lucide's ISC notice is in NOTICE and LICENSES/ISC-Lucide.txt.
The fonts (`font8x16.h`, `overlay/share/fonts/*.bdf`) are original work by this
project under the MIT license, not copies of any third-party font.


7. Honest limits of this document
---------------------------------
This is a good-faith compliance pass written by the project, not a legal opinion.
Licensing law differs by jurisdiction, and no statement here is a warranty that a
particular use (in particular, selling hardware with this OS preinstalled or using
the "Magnesium" name commercially) is free of risk. If the stakes are commercial,
have a lawyer review NOTICE, LICENSE and this file before you ship.
