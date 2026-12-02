/*
 * icons.c - loads desktop icon PNG files from the OS filesystem and caches
 * them at the sizes the desktop uses. Files are decoded once per size.
 * Original code by alxa, MIT licensed.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "icons.h"
#include "gfx.h"
#include "imgcodec.h"

#define ICON_CACHE 96

struct icon_ent {
    char name[24];
    int size;
    int missing;
    uint32_t *px;
};

static struct icon_ent cache[ICON_CACHE];
static int ncache;

static const char *icon_dir(void) {
    const char *e = getenv("MG_ICON_DIR");
    return e && e[0] ? e : "/share/icons";
}

const uint32_t *icon_px(const char *name, int size) {
    if (!name || !name[0] || size <= 0 || size > 256) return NULL;
    for (int i = 0; i < ncache; i++)
        if (cache[i].size == size && !strcmp(cache[i].name, name))
            return cache[i].missing ? NULL : cache[i].px;
    if (ncache >= ICON_CACHE) return NULL;

    struct icon_ent *e = &cache[ncache++];
    snprintf(e->name, sizeof e->name, "%s", name);
    e->size = size;
    e->missing = 1;
    e->px = NULL;

    char path[320], err[128];
    snprintf(path, sizeof path, "%s/%s.png", icon_dir(), name);
    mg_image src = { 0, 0, NULL };
    if (img_load_file(path, &src, err, sizeof err) != 0) return NULL;
    mg_image dst = { 0, 0, NULL };
    if (img_resample(&src, size, size, &dst) == 0 && dst.px) {
        e->px = dst.px;
        e->missing = 0;
    }
    img_free(&src);
    return e->missing ? NULL : e->px;
}

int icon_draw(const char *name, int x, int y, int size) {
    const uint32_t *px = icon_px(name, size);
    if (!px) return 0;
    gfx_blit_alpha(x, y, size, size, px, size);
    return 1;
}
