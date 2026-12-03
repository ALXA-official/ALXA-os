/*
 * icons.h - desktop icon files from the OS filesystem (/share/icons/<name>.png).
 * Original code by alxa, MIT licensed.
 */
#ifndef MG_ICONS_H
#define MG_ICONS_H

#include <stdint.h>

/* Icon pixels (0xAARRGGBB, size*size) for a named icon, scaled to size.
 * Returns NULL when the file is missing; callers then draw a text fallback.
 * MG_ICON_DIR overrides the directory (used by host tests). */
const uint32_t *icon_px(const char *name, int size);

/* Draw an icon at x,y. Returns 1 if an icon was drawn. */
int icon_draw(const char *name, int x, int y, int size);

#endif
