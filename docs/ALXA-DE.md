# ALXA DE: architecture, status and roadmap

This document is the plan for ALXA DE, the desktop environment on Magnesium OS.
It was written after inspecting the code in this repository (commit `dd26a58`
and later). Every "Done" below was checked in the code or in an offscreen
render. Nothing is marked Done on the strength of a plan.

## 1. What the operating system is today

| Area | Fact (source) |
|---|---|
| Language | C, about 14,600 lines in the OS sources (not counting `third_party/`). Shell for build scripts, Python for the ISO writer (`make-iso.py`). |
| Kernel | Linux 6.12.1, built from source by `build.sh` with a generated minimal config. Not a custom kernel. |
| Init | No systemd. The OS binary `init` is built from `boot.c`, `shell.c`, `users.c`, `line.c`, `cmds.c`, `editor.c`, `registry.c`, `gfx.c`, `gui*.c`, `media_apps.c`, `imgcodec.c`, `cursorfile.c`, `extapp.c`, `net.c` and is PID 1. |
| Display | Direct DRM/KMS through raw `ioctl` calls (`gfx.c`). No libdrm, no X11, no Wayland, no Mesa. Rendering is software only. |
| Display drivers enabled | virtio-gpu, bochs, vmwgfx, vboxvideo, cirrus, qxl, hyperv, simpledrm, and the native KMS drivers i915, radeon, amdgpu, nouveau. |
| Input | evdev (PS/2, USB HID, VirtIO input). |
| Networking | Kernel sockets (`AF_INET`, `AF_PACKET`) under a user-space stack in `net.c` (DHCP, DNS, HTTP client). Ethernet drivers: virtio-net, e1000/e1000e, r8169, pcnet32, USB CDC Ethernet. |
| Storage | NVMe, AHCI, USB storage, ext2, VFAT. |
| Users | `users.c` with a login screen (`gui_login`). |
| Libraries linked | `-lcrypt -lm` only. |

**Not in the kernel config at all:** sound (no `SND`), Wi-Fi (no `WLAN` or `CFG80211`), Bluetooth,
battery/power-supply drivers, netfilter (firewall). ACPI is on, but no power
management is configured on top of it.

**The sandbox limits:** it can reach GitHub, npm and PyPI. It cannot reach Debian
mirrors or kernel.org. Anything that needs a Debian package has to be built on a
machine with mirror access.

## 2. Status of the requested features

Status key: **Done** = working and checked. **Partial** = some of it works.
**Missing** = not present. **Blocked** = needs kernel, firmware or userspace work
outside this repo.

### 2.1 Interface

| Feature | Status | Notes |
|---|---|---|
| Desktop icons | Partial | Desktop shortcuts and `~/Desktop` folder icons with saved positions. |
| Customisable taskbar | Partial | Floating or docked style, pinning. |
| Start menu / launcher | Done | Tiles and search over programs, tools and settings. |
| Notification center | Missing | Only a transient toast. |
| System tray | Missing | Taskbar has no tray icons. |
| Clock | Done | 12/24 h, seconds, date options. |
| Calendar | Missing | |
| Quick settings | Missing | |
| Desktop widgets | Missing | |
| Virtual desktops | Missing | One workspace only. |
| Window snapping | Missing | Maximise, minimise and edge resize exist. No half-screen snap. |
| Window animations | Missing | Not started. The engineering rules ask for no unnecessary animation, so this is low priority. |
| Alt+Tab switching | Missing | |
| Search | Partial | Start search covers programs, tools and settings. No file contents. |
| Context menus | Done | Desktop and window menus. |
| Drag and drop | Partial | Window move and resize, desktop icons. No drag between apps or from the file manager. |
| Keyboard shortcuts | Partial | A fixed set. Not customisable. |
| Multiple monitors | Missing | `gfx.c` picks the first connected output and one CRTC. |
| Custom wallpapers | Done | Gradient, solid colour, picture (BMP, PNG, JPG and others). |
| Light and dark themes | Partial | 8 themes. Frost is bright, Magnesium and Obsidian are dark. No switch between light and dark, no automatic switching. |
| Custom accent colours | Done | 8 accents plus manual hex overrides. |
| Interface scaling | Missing | Only the screen resolution can change. |
| Smooth fonts | Done | Anti-aliased 8x16 and 16x32 glyph tables in `gfx.c`. |
| Frosted glass | Done (own design) | VaporGlass: blur, translucency and sheen. This is our own look, drawn from scratch, not a copy of any other OS's assets or icons. |
| 60 Hz and higher refresh | Done | 24 to 240 Hz (200 fps preset), default 60 Hz. Settings > Display has an Unlimited frame rate checkbox for no cap at all. |
| Custom mouse cursor | Done | PNG, `.cur` and `.ani` (animated). Animation verified in the software path only. |

### 2.2 File manager (the Files app)

| Feature | Status |
|---|---|
| Tabs, multiple windows | Missing |
| Split view | Missing |
| File previews | Missing (images can be opened in the Picture Viewer) |
| Search | Missing |
| Sorting and filtering | Missing |
| Bookmarks and favourites | Partial (fixed place list in the sidebar) |
| Recent files | Missing |
| Trash | Missing |
| Copy, paste, move | Missing (only create, delete, reload) |
| Delete | Done |
| Rename many files | Missing |
| ZIP archives | Missing |
| Permissions | Missing in the GUI (`chmod` exists in the shell) |
| Hidden files | Missing in the GUI |
| Network locations | Missing |
| USB drives | Partial (a "Data Disk" place) |
| Storage information | Partial (Settings > Memory and disks) |

### 2.3 System settings

| Settings page | Status | Notes |
|---|---|---|
| Display: resolution, refresh, glass | Partial | Resolution, 24-240 Hz cap or unlimited, VaporGlass, frame draw time. No scaling, no multi-monitor. |
| Sound | Blocked | No sound support in the kernel. |
| Network (wired) | Partial | DHCP or manual config, status, Network Center. |
| Wi-Fi | Blocked | No Wi-Fi stack in the kernel or userspace. |
| Bluetooth | Blocked | Not in the kernel. |
| Power and battery | Missing | "Power" only holds Restart, Shut down and Log out. |
| Keyboard | Missing | |
| Mouse and touchpad | Missing | Speed and layout are not exposed as settings. |
| Language and region | Missing | |
| Date and time | Partial | "Set the clock". |
| User accounts | Partial | Passwords and the "You" page. |
| Privacy and security | Missing | |
| Firewall | Blocked | netfilter is not enabled. |
| App management, default apps | Missing | |
| Startup apps | Partial | One toggle: open the desktop at login. |
| Accessibility | Missing | |
| Themes and appearance | Done | Themes, accents, VaporGlass, manual tuning. |
| System information | Partial | About page (uptime and so on). |
| Update management | Missing | The OS has no update system yet. |

### 2.4 Built-in applications

| Application | Status | Notes |
|---|---|---|
| File manager | Partial | See 2.2. |
| Text editor | Partial | Notes app. |
| Terminal | Done | |
| Calculator | Done | Built in, and a standalone version (`/programs/extcalc`) that runs as its own process over MAP. |
| Screenshot | Missing | |
| Image viewer | Done | Opens PNG, JPEG, BMP, GIF, TGA, PSD, HDR, PIC and PNM. Shown as a window, not yet a standalone app. |
| PDF viewer | Missing | |
| Media player | Partial | MPEG-1 video only. No audio. No MP4 or H.264 yet. |
| Archive manager | Missing | |
| System monitor and task manager | Partial | "System & Driver Monitor": CPU, memory, tasks, drivers. |
| Disk manager | Missing | |
| Software centre | Blocked | The OS has no package repository or package manager. |
| Document viewer | Partial | Text only, through Notes. |
| Calendar, Clock app | Missing | Clock exists only in the taskbar. |
| Clipboard manager | Missing | |
| Network manager | Partial | Network Center. |
| Bluetooth manager | Blocked | |
| Web browser | Partial | HTTP only, no HTTPS, no scripts, no CSS. |

### 2.5 Advanced features

| Feature | Status |
|---|---|
| Global app search | Partial (Start search) |
| Universal settings search | Partial (Start search includes settings) |
| Clipboard history | Missing |
| Advanced window management | Missing |
| Custom shortcuts | Missing |
| Desktop widgets | Missing |
| Multiple user sessions | Missing |
| Automatic theme switching | Missing |
| Night light | Missing (needs a gamma adjustment path in DRM) |
| Focus mode and Do Not Disturb | Missing (depends on the notification center) |
| Session restore | Missing |
| App autostart | Partial (one toggle) |
| Per-app audio | Blocked (no audio) |
| Resource monitoring | Done (System Monitor) |
| Update notifications | Missing |
| Custom desktop layouts | Partial (icon positions are saved) |
| Accessibility tools | Missing |
| Gestures | Missing (no touchpad support configured) |

## 3. Architecture decision

### 3.1 The problem with the current shape

The whole OS is one static binary, `init`, which runs as root and contains the
shell, the network stack, the desktop, and all built-in apps. This breaks several
requirements in the ALXA DE brief:

- **Never run everything as root.** Corrected after reading `boot.c`: the init
  process and the network stack run as root, but a login session drops to the
  login user (`setuid`, with a check that privileges are gone) before the shell or
  desktop starts. So the desktop already runs unprivileged. What is still root: init,
  the network setup, and the reboot and power-off calls.
- **A crash in one app must not take down the desktop.** Built-in apps run in the
  desktop process. Only standalone apps are isolated. Calculator is the first
  standalone app.
- **A crash must not end the session.** Before Phase 1 step 2, a crashed desktop
  ended the session and returned to the login screen.
- **Components restart independently.** Partly fixed in step 2 (the desktop worker
  restarts). Full independence needs the shell and apps in separate processes.
- **Single file size.** `gui.c` alone is 3,800 lines and holds the window manager,
  taskbar, Start menu, settings and desktop icons.

### 3.2 Recommended direction: keep the native stack, split it into processes

The options are:

- **A. Keep the native C stack and split it into processes.** The DRM renderer,
  widgets and apps already work. The MAP protocol (`mgap_proto.h`) already gives
  apps their own process with shared-memory frames and input over a socket. This
  is the lowest-risk route, and it boots in this sandbox.
- **B. Move to Wayland with standard toolkits.** This is what GNOME, KDE and most
  modern Linux desktops do. It needs libdrm, libinput, libxkbcommon, a compositor
  library (wlroots or our own), Mesa for acceleration, and a font and toolkit stack.
  Almost none of that is in the repo, and most of it has to come from a Debian
  mirror that this sandbox cannot reach. It means rewriting the desktop, and it
  would replace the working renderer.

**Recommendation: A.** Build the process split first. The MAP protocol is close to
the Wayland model (client buffers, input over a socket), so a later move to B stays
possible without rewriting apps.

### 3.3 Target process model

```
init (root, PID 1)            starts services, reaps children, restarts them
 ├─ alxa-svc (root, minimal)  network config, mounts, power, rfkill, firewall.
 │                            Accepts requests on a Unix socket and checks the
 │                            caller's uid. Nothing else runs as root.
 ├─ login                     runs the user's session
 └─ alxa-session (per user)   session manager: starts the shell, watches it,
     ├─ alxa-shell            compositor + panel + Start + notifications
     ├─ MAP apps              one process per app (calc, notes, files, ...)
     └─ autostart items
```

- The shell and the apps run as the logged-in user, never as root.
- If the shell or an app crashes, the session manager restarts it. Open windows
  are lost only for the crashed component.
- Settings writes go through a temp file, `fsync`, then `rename`. This is the
  "reliable settings" rule.
- Logs go to a file (`/var/log/alxa/`), with a rotation limit.

### 3.4 Proposed source layout

The current build compiles everything into one binary. The split changes the build
script (`build.sh`), which will be updated in the same change as each move.

| Directory | Contents | Status |
|---|---|---|
| `lib/` | `gfx`, `imgcodec`, `cursorfile`, `registry`, `log`, `atomic` file writes | Partly exists in the top-level directory. Move later, no behaviour change. |
| `shell/` | Window manager, taskbar, Start menu, desktop icons, notifications | `shell/gui.c` and `shell/gui.h` (moved in Phase 1 step 1). `gui_apps.c` still top-level. Split `gui.c` by feature. |
| `session/` | Session supervisor: restarts a crashed shell or desktop worker | `session/supervise.c`, `session/supervise.h` (Phase 1 step 2). |
| `apps/` | Built-in apps. Each one becomes a MAP program over time. | `media_apps.c`, `gui_apps.c` today. |
| `programs/` | Standalone programs and `mgapp.h` | Exists. Calculator is here. |
| `svc/` | Privileged helper and the policy check | Not started. |
| `mgap_proto.h`, `extapp.c` | App protocol and desktop host | Exists. |

## 4. Dependencies and compatibility

- **Kernel:** Linux 6.12.1 with the config in `build.sh`. New hardware needs kernel
  options added there, plus firmware files (from upstream `linux-firmware`).
- **Firmware:** the kernel loads firmware from `/lib/firmware`. The repo must ship
  only firmware whose licence allows redistribution. Firmware for Wi-Fi, Bluetooth
  and audio is needed before those features can work.
- **Userspace libraries:** none beyond libc, libcrypt and libm today. Anything
  added (a decoder, a PDF parser, a zip reader) should be single-file C code
  where possible, so the static build stays simple.
- **Borrowing drivers:** this is the approach you asked for. The kernel already has
  the drivers. The work is turning them on, shipping the firmware, and writing a
  small userspace controller where the kernel does not provide one.

## 5. Roadmap

Sizes are relative effort (S, M, L, XL), not dates.

### Phase 1: foundation (M to L)

Goal: a split, restartable, non-root session.

1. **Done.** Move the shell into `shell/` (`gui.c`, `gui.h`). Checked by
   rendering four desktop scenes before and after the move. The frames differ only in
   the clock digit, which changes with time.
2. **Done (first part).** Session supervisor in `session/supervise.c`. A worker killed
   by a signal restarts after one second. Five crashes in a row return to login. A
   worker that ran for 60 seconds resets the count. Tested on the host with a worker
   that crashes twice and then exits (passes), and one that always crashes (gives up
   after five). Not yet tested through a real login on boot, because that needs PID 1.
   Still open: a separate `alxa-session` program with its own autostart and
   per-user restart counter.
3. Write `svc/alxa-svc`, root-only, with a Unix socket and uid checks. First
   operations: network configuration and reboot or power-off. Move the existing
   root-only calls behind it.
4. Run the shell and apps as the login user. Check file permissions on the
   registry and users databases.
5. Atomic settings writes and a log file.
6. Remove or confirm the unused files `init.c` (not in the build) and `init.c~`
   (an editor backup tracked in git).

**Acceptance:**
- Killing the shell restarts it within 2 seconds, and the session keeps running.
  (Host-tested for the supervisor. Boot test pending.)
- Killing a built-in app does not kill the shell.
- No process other than `init` and `alxa-svc` runs as root in a normal session.
- A settings write interrupted with `kill -9` leaves the old file intact.

### Phase 2: shell core (L)

- Virtual desktops (at least 4), window snapping to halves and quarters,
  Alt+Tab with a switcher, and customisable keyboard shortcuts.
- Notification center with a history, and Do Not Disturb (focus mode) as a
  filter on it.
- System tray with an icon protocol, quick settings panel, and calendar.
- Multiple monitors: DRM can drive several connectors, each with its own CRTC. This
  means extending `gfx.c` from one chosen output to a list of outputs. Each output
  gets its own layout.
- Interface scaling for each output.

**Acceptance:** each feature has a test in the offscreen harness (`MG_TEST_*`
hooks), and a screenshot checked by eye. Multi-monitor is tested in QEMU with two
virtio-gpu outputs before it is claimed.

### Phase 3: hardware (XL, one item at a time)

Order as I'd suggest, cheapest first:

1. **Power and battery (S to M).** Enable the ACPI battery and AC drivers. Read
   `/sys/class/power_supply`. Add suspend and resume, and a power page in Settings.
2. **Keyboard and mouse settings (S).** Layout and speed through evdev or the
   kernel input layer.
3. **Sound (L).** Enable `SND` and the HDA driver. Expose ALSA through a mixer
   service. Per-app volume needs the service to track apps (later).
4. **Wi-Fi (XL).** Enable `CFG80211` and `MAC80211`, add the chipset driver and
   firmware, and write a WPA supplicant equivalent. This is the largest single item.
5. **Bluetooth (XL).** Enable `BT` and the USB driver, add firmware, and write a
   pairing manager.
6. **Firewall (M).** Enable netfilter and write a small policy front end in `svc`.

Items 4 and 5 should each start with a test on a real device. QEMU does not
emulate those chipsets.

### Phase 4: applications (L to XL, several items)

- **Files, complete (XL).** Tabs, split view, copy, move, trash, rename-many,
  permissions, hidden files, search, previews (reusing `imgcodec`), network
  locations, bookmarks and recent files. Each feature is a separate change.
- **Screenshot (S).** Capture the framebuffer through the shell.
- **Clipboard manager (S).** A history kept by the shell, shared with apps through
  MAP.
- **Clock and Calendar apps (S).**
- **Archive manager (M).** ZIP read first (inflate), then write.
- **Disk manager (M).** Partitions and mounts from sysfs and the block layer.
- **Video (L, after audio).** MP4 container and H.264 decoding. H.264 licensing
  must be checked before it ships.
- **PDF viewer (XL).** A parser and renderer. Start with text extraction.
- **Software centre (blocked).** Needs a package repository and a package format.
  The OS has neither today.

### Phase 5: advanced features (L each)

Global and settings search with an index, widgets, automatic theme switching and
night light (needs DRM gamma), session restore, autostart rules, custom layouts,
accessibility (high contrast, keyboard navigation, larger text, then a screen
reader), gestures for touchpads, and multiple user sessions.

## 6. Engineering rules for each change

- Build with `-Wall -Wextra` and fix warnings in the files you touch.
- Test every new component in the offscreen harness before the next change.
- Show a screenshot for every visible change, and do not claim a feature works
  until it has been seen working.
- Keep each change to one feature. Commit and push per feature.
- Do not claim a feature that needs hardware this sandbox cannot test. Say so in
  the commit message and in this file.

## 7. Open decisions

1. Architecture direction: A (native stack, split) or B (Wayland and standard toolkits).
2. Hardware order (Section 5, Phase 3).
3. Whether a software centre is wanted, which needs a package repository.
4. Whether H.264 decoding should use an existing library or be written here.
