/*
 * texteditor.c - the Text Editor as a standalone program (/programs/texteditor).
 * The editor logic and drawing are in shell/texteditor.c; this file runs them in
 * their own process, draws the window body and forwards input and menu picks.
 *   texteditor [file]
 * Original code, MIT licensed.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include "appkit.h"
#include "../gfx.h"
#include "../shell/texteditor.h"

#define BODY_W 716
#define BODY_H 440

static const char *const menu_file[] = {
    "New        Ctrl+N", "Open...    Ctrl+O", "Save       Ctrl+S", "Save As...", "Close", NULL
};
static const char *const menu_edit[] = {
    "Select All  Ctrl+A", "Cut        Ctrl+X", "Copy       Ctrl+C", "Paste      Ctrl+V", NULL
};

static void draw(void) {
    texted_draw(0, 0, BODY_W, BODY_H, 1);
    appkit_present();
}

int main(int argc, char **argv) {
    texted_open(argc > 1 ? argv[1] : NULL);
    char title[64];
    texted_title(title, sizeof title);
    if (appkit_open(title, BODY_W, BODY_H) != 0) {
        fprintf(stderr, "texteditor: start it from the desktop\n");
        return 1;
    }
    appkit_set_menu(0, "File", menu_file);
    appkit_set_menu(1, "Edit", menu_edit);
    draw();

    for (;;) {
        struct mgap_msg m;
        int r = appkit_next(&m, 500);       /* 500 ms: redraw for the caret */
        if (r < 0) break;                   /* desktop went away */
        if (r == 0) { draw(); continue; }

        switch (m.type) {
        case MGAP_MOUSE:
            if (m.c == MGAP_PRESS && m.d == 0) texted_press(m.a, m.b);
            else if (m.c == MGAP_MOVE) texted_drag(m.a, m.b, 0);
            else if (m.c == MGAP_RELEASE) texted_drag(m.a, m.b, 1);
            break;
        case MGAP_KEY:
            texted_key(m.a);
            break;
        case MGAP_MENU_ACT:
            if ((m.a == 0 || m.a == 1) && texted_menu(m.a, m.b) && texted_close_ok()) return 0;
            break;
        case MGAP_CLOSE_REQ:
            if (texted_close_ok()) return 0;   /* unsaved text: stay and show the warning */
            break;
        case MGAP_QUIT:
            return 0;
        default:
            break;
        }
        texted_title(title, sizeof title);
        appkit_set_title(title);
        draw();
    }
    return 0;
}
