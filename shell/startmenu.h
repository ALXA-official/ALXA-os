/*
 * startmenu.h - the full-screen Start menu (shell/startmenu.c).
 * Original code by alxa, MIT licensed.
 */
#ifndef MG_STARTMENU_H
#define MG_STARTMENU_H

#include "gfx.h"

/* Hotspot actions for the Start menu (ids 300..309). */
enum {
    ACT_SM_BASE = 300,
    ACT_SM_CELL = 300,   /* app or folder tile: a = cell index */
    ACT_SM_BACK = 301,   /* "All apps" button inside a folder */
    ACT_SM_TITLE = 302,  /* folder name: click to rename */
    ACT_SM_SYS = 303,    /* system row: a = system action (see ui_system_action) */
    ACT_SM_END = 310
};

void startmenu_open(void);                       /* load the layout, reset the view */
void startmenu_draw(int W, int H);               /* full-screen overlay + hotspots */
void startmenu_hotspot(int act, int a, int b, int mx, int my); /* press on a hotspot */
int  startmenu_mouse(const struct gfx_mouse *m); /* drag, release, wheel; 1 = used */
int  startmenu_key(int k);                       /* 1 = used */

#endif
