/*
 * appkit.h - runtime for standalone Magnesium OS apps (the programs directory).
 * An app is its own process. It draws into its shared buffer with the same gfx
 * calls as the desktop, and the desktop shows the buffer in a window with its
 * title bar and menu bar. The app defines its menus and receives the picks.
 * Original code, MIT licensed.
 */

#define _GNU_SOURCE
#ifndef MG_APPKIT_H
#define MG_APPKIT_H

#include "mgapp.h"

/* Open the window with a body of w x h pixels. Returns 0, or -1 when the app was
 * not started by the desktop. After this, gfx calls draw into the window. */
int  appkit_open(const char *title, int w, int h);

/* Tell the desktop the window title (sent only when it changes). */
void appkit_set_title(const char *title);

/* Define menu m: title, then NULL-terminated item labels (at most MGAP_ITEMS). */
void appkit_set_menu(int m, const char *title, const char *const *items);

/* Show the buffer on the desktop. */
void appkit_present(void);

/* Wait up to timeout_ms for a desktop message. 1 = message, 0 = timeout, -1 = desktop gone. */
int  appkit_next(struct mgap_msg *m, int timeout_ms);

#endif
