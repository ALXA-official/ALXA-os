/*
 * appkit.c - implementation of appkit.h, plus the few shell callbacks that the
 * shared window code (shell/texteditor.c) expects from gui.c.
 * Original code, MIT licensed.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "appkit.h"
#include "../gfx.h"
#include "../gui_apps.h"
#include "../shell/theme.h"
#include "../registry.h"

static char appkit_title[64];

int appkit_open(const char *title, int w, int h) {
    if (mgapp_open(title, w, h) != 0) return -1;
    gfx_target_set(mgapp_px, mgapp_w, mgapp_h);
    snprintf(appkit_title, sizeof appkit_title, "%s", title ? title : "");
    return 0;
}

static void send_simple(const struct mgap_msg *m) {
    if (mgapp_fd < 0) return;
    (void)send(mgapp_fd, m, sizeof *m, MSG_NOSIGNAL);
}

void appkit_set_title(const char *title) {
    if (!title || strcmp(title, appkit_title) == 0) return;
    snprintf(appkit_title, sizeof appkit_title, "%s", title);
    struct mgap_msg m;
    memset(&m, 0, sizeof m);
    m.type = MGAP_TITLE;
    snprintf(m.text, sizeof m.text, "%s", title);
    send_simple(&m);
}

void appkit_set_menu(int mi, const char *title, const char *const *items) {
    if (mi < 0 || mi >= MGAP_MENUS) return;
    struct mgap_msg m;
    memset(&m, 0, sizeof m);
    m.type = MGAP_MENU_DEF;
    m.a = mi;
    m.b = -1;
    snprintf(m.text, sizeof m.text, "%s", title ? title : "");
    send_simple(&m);
    for (int i = 0; items && items[i] && i < MGAP_ITEMS; i++) {
        memset(&m, 0, sizeof m);
        m.type = MGAP_MENU_DEF;
        m.a = mi;
        m.b = i;
        snprintf(m.text, sizeof m.text, "%s", items[i]);
        send_simple(&m);
    }
}

void appkit_present(void) { mgapp_present(); }

int appkit_next(struct mgap_msg *m, int timeout_ms) { return mgapp_next(m, timeout_ms); }

/* ---- shell callbacks used by shared window code ---- */

void ui_get_theme(struct ui_theme *out) {
    struct theme_look look;
    theme_load(&look);
    out->win      = look.p.win;
    out->win_alt  = look.p.win_alt;
    out->winfg    = look.p.winfg;
    out->titleoff = look.p.titleoff;
    out->border   = look.p.border;
    out->muted    = look.p.muted;
    out->sel      = look.p.sel;
    out->input_bg = look.p.input_bg;
    out->ok       = look.p.ok;
    out->bad      = look.p.bad;
    out->acc      = look.acc;
    out->accfg    = look.accfg;
    out->radius   = look.radius;
}

/* Hotspots and clip regions belong to the desktop; the app routes input itself. */
void ui_hot_add(int x, int y, int w, int h, int act, int a, int b) { (void)x; (void)y; (void)w; (void)h; (void)act; (void)a; (void)b; }
void ui_set_clip(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
