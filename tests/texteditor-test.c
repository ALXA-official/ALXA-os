/* Host unit test for shell/texteditor.c: drives the editor with key codes and checks the saved file.
 * Run from tests/:  gcc -std=gnu11 -Wall -I.. -I../shell texteditor-test.c -o /tmp/te && /tmp/te
 * Drawing functions are stubbed, so only editing, selection, and saving are exercised. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gfx.h"
#include "gui_apps.h"

/* Drawing stubs: the test only checks editing and saving. */
void gfx_rect_alpha(int x, int y, int w, int h, uint32_t rgb, int alpha) { (void)x;(void)y;(void)w;(void)h;(void)rgb;(void)alpha; }
void gfx_rect(int x, int y, int w, int h, uint32_t rgb) { (void)x;(void)y;(void)w;(void)h;(void)rgb; }
void gfx_hline(int x, int y, int w, uint32_t rgb) { (void)x;(void)y;(void)w;(void)rgb; }
void gfx_vline(int x, int y, int h, uint32_t rgb) { (void)x;(void)y;(void)h;(void)rgb; }
int  gfx_text(int x, int y, const char *s, uint32_t fg, int bold, int scale, int max_px) { (void)x;(void)y;(void)s;(void)fg;(void)bold;(void)scale;(void)max_px; return 0; }
int  gfx_text_width(const char *s, int scale) { (void)scale; return (int)strlen(s) * 8; }
void ui_get_theme(struct ui_theme *t) { memset(t, 0, sizeof *t); }
void ui_hot_add(int x, int y, int w, int h, int act, int a, int b) { (void)x;(void)y;(void)w;(void)h;(void)act;(void)a;(void)b; }

#include "../shell/texteditor.c"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void type(const char *s) { for (; *s; s++) texted_key((unsigned char)*s); }

static char *slurp(const char *p) {
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    static char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

static void save_as(const char *path) {
    texted_key(19);                       /* Ctrl+S: no file yet, so Save As prompt opens */
    for (int i = 0; i < 300; i++) texted_key(127);
    type(path);
    texted_key(13);
}

static void check_file(const char *path, const char *expected) {
    char *actual = slurp(path);
    CHECK(actual != NULL);
    if (actual) CHECK(strcmp(actual, expected) == 0);
}

int main(void) {
    setenv("HOME", "/tmp/magnesium-texteditor-test-data", 1);
    system("mkdir -p /tmp/magnesium-texteditor-test-data && rm -f /tmp/magnesium-texteditor-test-data/*.txt");

    texted_open(NULL);
    type("abc"); texted_key(13); type("def");       /* abc / def */
    texted_key(127);                                 /* abc / de */
    CHECK(nln == 2 && strcmp(ln[1].s, "de") == 0);
    texted_key(GK_LEFT); texted_key(GK_LEFT);        /* line 1 col 0 */
    texted_key(GK_LEFT);                             /* end of line 0 */
    type("X");                                       /* abcX */
    CHECK(strcmp(ln[0].s, "abcX") == 0);
    texted_key(8);                                   /* back to abc */
    CHECK(strcmp(ln[0].s, "abc") == 0 && cc == 3);

    texted_key(1);                                   /* Ctrl+A select all */
    texted_key(3);                                   /* Ctrl+C */
    texted_key(GK_END);                             /* collapse selection */
    texted_key(22);                                  /* Ctrl+V: abc\nde pasted at the end */
    CHECK(nln == 3 && strcmp(ln[0].s, "abc") == 0 && strcmp(ln[1].s, "deabc") == 0 && strcmp(ln[2].s, "de") == 0);

    /* Selection by mouse across lines, then delete */
    doc_reset();
    type("hello"); texted_key(13); type("world");
    top = 0; left_col = 0; bx = 0; by = 0; textx = 40; bw = 400; bh = 320; rows_last = 20;
    texted_press(textx + 1 * 8, 0 * 16 + 4);         /* line 0, col 1 */
    texted_drag(textx + 3 * 8, 1 * 16 + 4, 1);       /* to line 1, col 3 */
    texted_key(127);                                 /* delete selection: "h" + "ld" */
    CHECK(nln == 1 && strcmp(ln[0].s, "hld") == 0);

    /* Save as, then reopen, edit, save again */
    doc_reset();
    type("line one"); texted_key(13); type("line two");
    save_as("/tmp/magnesium-texteditor-test-data/a.txt");
    check_file("/tmp/magnesium-texteditor-test-data/a.txt", "line one\nline two");

    /* Unsaved change: the first close request only warns */
    type("!");
    CHECK(texted_close_ok() == 0);
    CHECK(texted_close_ok() == 1);

    texted_open("/tmp/magnesium-texteditor-test-data/a.txt");
    CHECK(nln == 2 && strcmp(ln[1].s, "line two") == 0);
    texted_key(GK_DOWN);
    texted_key(GK_END);
    type("3");
    texted_key(19);                                  /* Ctrl+S on a named file */
    check_file("/tmp/magnesium-texteditor-test-data/a.txt", "line one\nline two3");

    /* A trailing newline survives a save and reload */
    doc_reset();
    type("x"); texted_key(13);
    texted_key(19);
    check_file("/tmp/magnesium-texteditor-test-data/a.txt", "x\n");
    texted_open("/tmp/magnesium-texteditor-test-data/a.txt");
    CHECK(nln == 2 && strcmp(ln[0].s, "x") == 0 && strcmp(ln[1].s, "") == 0);

    /* Oversized and unreadable files must not replace the current document. */
    doc_reset();
    type("keep this document");
    /* This section tests I/O failures, not the separate unsaved-changes guard. */
    dirty = 0;
    const char *large_path = "/tmp/magnesium-texteditor-test-data/too-large.txt";
    FILE *large = fopen(large_path, "wb");
    CHECK(large != NULL);
    if (large) {
        for (size_t i = 0; i <= MAX_FILE; i++) fputc('x', large);
        CHECK(fclose(large) == 0);
        errno = 0;
        texted_open(large_path);
        CHECK(errno == EFBIG || strstr(msg, "File too large") != NULL);
        CHECK(nln == 1 && strcmp(ln[0].s, "keep this document") == 0);
        CHECK(strncmp(msg, "Open failed:", 12) == 0);
        unlink(large_path);
    }

    /* Opening a directory fails with an I/O error and preserves the buffer. */
    texted_open("/tmp/magnesium-texteditor-test-data");
    CHECK(nln == 1 && strcmp(ln[0].s, "keep this document") == 0);
    CHECK(strncmp(msg, "Open failed:", 12) == 0);

    printf(fails ? "texteditor: %d failure(s)\n" : "texteditor: all checks passed\n", fails);
    return fails ? 1 : 0;
}
