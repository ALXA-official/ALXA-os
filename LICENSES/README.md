# License texts

Full texts of every license that applies to something we ship. The mapping from
component to license is in [`../NOTICE`](../NOTICE); the source offer that
accompanies our binary releases is [`../SOURCE_OFFER.md`](../SOURCE_OFFER.md).

| File | Applies to |
| --- | --- |
| `MIT.txt` | Magnesium OS userspace, pl_mpeg, stb_image (also public domain) |
| `GPL-2.0.txt` | Linux kernel `bzImage` (GPL-2.0-only, unmodified upstream 6.12.1) |
| `Linux-syscall-note.txt` | Exception on the kernel's user-space API headers |
| `LGPL-2.1.txt` | glibc and libxcrypt, statically linked into `init` |
| `BSD-2-Clause-Limine.txt` | Limine bootloader binaries redistributed in the ISO |
| `ISC-Lucide.txt` | Lucide icon glyphs used to generate `/share/icons/*.png` |

`GPL-2.0.txt` is the copy shipped with Linux 6.12.1 (`LICENSES/preferred/GPL-2.0`);
`BSD-2-Clause-Limine.txt` is Limine's own `COPYING`; `ISC-Lucide.txt` is Lucide's
own `LICENSE`. They are reproduced verbatim, including the per-project copyright
lines, as those licenses require.
