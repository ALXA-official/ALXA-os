/*
 * Magnesium OS - desktop render test (runs on the build host, no VM needed).
 *
 * The desktop is opened on an off-screen framebuffer (MG_TEST_FB), one frame is
 * drawn with a Settings and a Text Editor window open, and the resulting PPM is
 * inspected. This catches crashes and blank/broken compositing in the wallpaper
 * blit and the VaporGlass blur cache without booting a kernel.
 *
 * Build (same sources as build.sh's init):
 *   gcc -O2 -I. -Ishell tests/desktop-test.c shell/gui.c shell/icons.c \
 *       shell/startmenu.c shell/texteditor.c gui_apps.c media_apps.c imgcodec.c \
 *       cursorfile.c extapp.c net.c registry.c users.c line.c cmds.c shell.c \
 *       editor.c gfx.c session/supervise.c -o desktop-test -lcrypt -lm
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "version.h"

int gui_run(void);

#define TEST_W 1280
#define TEST_H 800
#define TEST_PPM "/tmp/mg-desktop-test.ppm"

static int fails;
static void check(int ok, const char *what) {
    printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) fails++;
}

int main(void) {
    unlink(TEST_PPM);
    setenv("MG_TEST_FB", TEST_PPM, 1);
    setenv("MG_TEST_RES", "1280x800", 1);
    setenv("MG_TEST_ONCE", "1", 1);
    setenv("MG_TEST_OPEN", "settings_dp,texteditor", 1);
    setenv("HOME", "/tmp", 1);

    printf("desktop: rendering one %dx%d frame off-screen...\n", TEST_W, TEST_H);
    int rc = gui_run();
    check(rc == 0, "desktop entered and left graphics mode cleanly");

    FILE *f = fopen(TEST_PPM, "rb");
    if (!f) { check(0, "frame was written"); puts("desktop: FAILED"); return 1; }
    char hdr[32] = "";
    size_t n = fread(hdr, 1, sizeof hdr - 1, f);
    hdr[n] = 0;
    check(memcmp(hdr, "P6\n1280 800\n255\n", 16) == 0, "header is P6 1280x800");
    if (memcmp(hdr, "P6\n1280 800\n255\n", 16) != 0) printf("  got header: %.24s\n", hdr);

    long expect = 16 + (long)TEST_W * TEST_H * 3;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 16, SEEK_SET);
    check(size == expect, "frame is a full 1280x800 RGB image");

    unsigned char *px = malloc((size_t)TEST_W * TEST_H * 3);
    if (!px) { fclose(f); puts("desktop: out of memory"); return 1; }
    size_t got = fread(px, 1, (size_t)TEST_W * TEST_H * 3, f);
    fclose(f);
    check(got == (size_t)TEST_W * TEST_H * 3, "frame data readable");

    /* A working desktop is colourful: wallpaper gradient, glass tints, text. */
    static unsigned char seen[1 << 16];
    long distinct = 0;
    for (long i = 0; i + 2 < (long)got; i += 3) {
        unsigned key = ((unsigned)px[i] >> 3) << 10 | ((unsigned)px[i + 1] >> 3) << 5 | ((unsigned)px[i + 2] >> 3);
        if (!seen[key]) { seen[key] = 1; distinct++; }
    }
    check(distinct > 150, "frame is not blank (many distinct colours)");

    /* The two windows are drawn over the middle of the desktop, the taskbar is
     * at the top. Both must differ from the bare wallpaper corners. */
    unsigned char *mid = px + ((size_t)(TEST_H / 2) * TEST_W + TEST_W / 2) * 3;
    unsigned char *bar = px + ((size_t)10 * TEST_W + TEST_W / 2) * 3;
    unsigned char *corner = px + ((size_t)(TEST_H - 4) * TEST_W + 4) * 3;
    check(memcmp(mid, corner, 3) != 0, "window area differs from the wallpaper");
    check(memcmp(bar, corner, 3) != 0, "taskbar is drawn");

    free(px);
    unlink(TEST_PPM);
    printf("desktop: %s (%ld distinct colours)\n", fails ? "FAILED" : "all checks passed", distinct);
    return fails ? 1 : 0;
}
