/*
 * texteditor.h - the Text Editor module (shell/texteditor.c), built into the
 * standalone program /programs/texteditor (programs/texteditor.c).
 * Original code by alxa, MIT licensed.
 */
#ifndef MG_TEXTEDITOR_H
#define MG_TEXTEDITOR_H

#include <stddef.h>

/* Hotspot action for the text area (ACT ids 280..289 are reserved here). */
#define ACT_TE_BODY 280

/* Open a file in the editor, or a new empty document when path is NULL.
 * If unsaved changes exist in another file, the current document is kept. */
void texted_open(const char *path);

/* Draw the editor into the window content area. */
void texted_draw(int x, int y, int cw, int ch, int active);

/* Window title, e.g. "Text Editor - notes.txt*". */
void texted_title(char *out, size_t n);

/* Mouse: press starts a caret/selection at mx,my; drag/release extend it.
 * texted_drag returns 1 if it used the event. */
void texted_press(int mx, int my);
int  texted_drag(int mx, int my, int released);
void texted_wheel(int d);

/* Keyboard input (keys from gfx_poll_event). */
void texted_key(int k);

/* Menu item (menu index m, item i). Returns 1 when the window should close. */
int  texted_menu(int m, int i);

/* 1 when the window may close now. With unsaved changes the first request
 * only warns; a second request discards the changes. */
int  texted_close_ok(void);

#endif
