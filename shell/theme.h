/*
 * theme.h - colour palettes and theme resolution, shared by the desktop shell
 * and the standalone apps (shell/theme.c). Original code, MIT licensed.
 */
#ifndef MG_THEME_H
#define MG_THEME_H

#include <stdint.h>

struct pal {
    uint32_t desk_top, desk_bot, bar, barfg, win, win_alt, winfg;
    uint32_t titleoff, titlefgoff, border, muted, sel, input_bg, ok, bad;
    uint32_t def_acc;
};

#define THEME_LIST  "Dark|Light|Magnesium|Frost|Aurora|Obsidian|Ember|Cobalt|Sakura|Classic"
#define THEME_COUNT 10
#define THEME_LIGHT   1
#define THEME_CLASSIC 9
#define ACCENT_LIST "Holo|Orange|Cyan|Emerald|Violet|Gold|Crimson|Mint"

/* The resolved look: palette with manual overrides applied, accent, text on accent, corner radius. */
struct theme_look {
    struct pal p;
    uint32_t acc, accfg;
    int idx;        /* index into THEME_LIST */
    int radius;     /* 0..16 */
};

/* Colours for a theme/accent preview, by index in THEME_LIST / ACCENT_LIST.
 * Used by the settings preview and the first-run setup. */
void     theme_palette_at(int idx, struct pal *out);
uint32_t theme_accent_at(int idx);
int      theme_accent_count(void);

/* Read Display/Theme, Display/Accent, the Manual hex keys and Display/CornerRadius from the registry. */
void theme_load(struct theme_look *o);

/* Helpers shared with the desktop's option parsing. */
int  theme_opt_index(const char *opts, const char *val);
int  theme_parse_hex(const char *s, uint32_t *out);
int  theme_lum(uint32_t c);

#endif
