/*
 * theme.c - palettes and theme resolution (see theme.h).
 * Original code, MIT licensed.
 */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "theme.h"
#include "registry.h"

static const struct pal pals[THEME_COUNT] = {
    /* 0: Dark (flat near-black blue-grey, cyan accent) */
    { 0x020409, 0x0A1220, 0x0C1017, 0xC7D0DC, 0x151A23, 0x1C222D, 0xE6ECF4,
      0x202634, 0x8B95A5, 0x2A3140, 0x6C7686, 0x173042, 0x0A0E15, 0x34D399, 0xF87171, 0x33B5E5 },
    /* 1: Light (white desktop, white windows, deep ink text) */
    { 0xFFFFFF, 0xF2F5FA, 0xFFFFFF, 0x111827, 0xFFFFFF, 0xF5F7FA, 0x111827,
      0xF1F4F8, 0x5B6472, 0xD0D7E2, 0x5B6472, 0xE3EAF6, 0xFFFFFF, 0x15803D, 0xDC2626, 0x3457C7 },
    /* 2: Magnesium (Signature deep slate-cobalt mineral glass) */
    { 0x071124, 0x132B4C, 0x0C1629, 0xE2ECF9, 0x111D33, 0x172642, 0xEAF2FC,
      0x1B2B48, 0x9FB3D1, 0x334B73, 0x8499BA, 0x22385E, 0x0B1322, 0x34D399, 0xF06565, 0x38BDF8 },
    /* 3: Frost (Arctic bright silver-ice crystal glass) */
    { 0xCFE2F7, 0x9EC0E6, 0xEEF4FC, 0x142033, 0xF7FAFF, 0xEBF1FA, 0x162235,
      0xDDE7F5, 0x4B5C78, 0xA8BBD8, 0x5E708E, 0xD2E3FA, 0xE6EEF9, 0x159957, 0xDC4C4C, 0x0284C7 },
    /* 4: Aurora (Northern-lights emerald & deep midnight teal) */
    { 0x051923, 0x0B3842, 0x081E28, 0xDCF7F2, 0x0C2530, 0x123240, 0xE6FAF6,
      0x163B4A, 0x92BDB8, 0x285E6E, 0x7BA8A3, 0x1B4A5B, 0x071820, 0x34D399, 0xF87171, 0x2DD4BF },
    /* 5: Obsidian (Ultra-dark carbon studio + luminous rim) */
    { 0x05070B, 0x101521, 0x090C12, 0xE5E9F2, 0x0E121B, 0x141A26, 0xECEFF6,
      0x1A2130, 0x8E9BB2, 0x2B364D, 0x77839B, 0x1F293D, 0x080B10, 0x4ADE80, 0xF87171, 0x60A5FA },
    /* 6: Ember (Volcanic warm copper & obsidian bronze) */
    { 0x1A0D08, 0x361A10, 0x1C0F0A, 0xF7E4D4, 0x24140E, 0x2E1B13, 0xF9ECE1,
      0x382118, 0xCCA892, 0x664232, 0xA48573, 0x4B2D20, 0x150B08, 0x6EE7B7, 0xFB7185, 0xFB923C },
    /* 7: Cobalt (Royal sapphire studio) */
    { 0x081438, 0x162F6E, 0x0C1A42, 0xE4ECFF, 0x102252, 0x162C66, 0xEDF2FF,
      0x1E377A, 0xA3B8E8, 0x3A58A6, 0x89A0D6, 0x254494, 0x0A1638, 0x34D399, 0xF87171, 0x60A5FA },
    /* 8: Sakura (Twilight plum & rose-quartz glass) */
    { 0x1C0E24, 0x381B3F, 0x1F1028, 0xF7E6F5, 0x281533, 0x331C40, 0xFAF0F9,
      0x3E234D, 0xCFA8CA, 0x6B3E7A, 0xAD86AA, 0x512D63, 0x180C20, 0x4ADE80, 0xFB7185, 0xF472B6 },
    /* 9: Classic (Crisp opaque flat workstation) */
    { 0x1B2838, 0x243447, 0x131B26, 0xE2E8F0, 0x1E293B, 0x263449, 0xF1F5F9,
      0x334155, 0x94A3B8, 0x475569, 0x94A3B8, 0x334155, 0x0F172A, 0x22C55E, 0xEF4444, 0x38BDF8 },
};


static const uint32_t accents[8] = {
    0x33B5E5, 0xFB923C, 0x22D3EE, 0x34D399, 0xC084FC, 0xFBBF24, 0xF43F5E, 0x2DD4BF
};


int theme_parse_hex(const char *s, uint32_t *out) {
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == '#') s++;
    else if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (strlen(s) < 6) return 0;
    uint32_t v = 0;
    for (int i = 0; i < 6; i++) {
        char c = s[i];
        int d = (c >= '0' && c <= '9') ? (c - '0') :
                (c >= 'a' && c <= 'f') ? (c - 'a' + 10) :
                (c >= 'A' && c <= 'F') ? (c - 'A' + 10) : -1;
        if (d < 0) return 0;
        v = (v << 4) | (uint32_t)d;
    }
    *out = v;
    return 1;
}

int theme_opt_index(const char *opts, const char *val) {
    if (!opts || !val) return -1;
    int i = 0;
    const char *p = opts;
    while (*p) {
        const char *e = strchr(p, '|');
        size_t l = e ? (size_t)(e - p) : strlen(p);
        if (strlen(val) == l && !strncasecmp(p, val, l)) return i;
        i++;
        if (!e) break;
        p = e + 1;
    }
    return -1;
}

int theme_lum(uint32_t c) {
    return (int)((((c >> 16) & 255) * 299 + ((c >> 8) & 255) * 587 + (c & 255) * 114) / 1000);
}

void theme_palette_at(int idx, struct pal *out) {
    if (idx < 0 || idx >= THEME_COUNT) idx = 0;
    *out = pals[idx];
}

uint32_t theme_accent_at(int idx) {
    if (idx < 0 || idx >= (int)(sizeof accents / sizeof accents[0])) return pals[0].def_acc;
    return accents[idx];
}

int theme_accent_count(void) { return (int)(sizeof accents / sizeof accents[0]); }

void theme_load(struct theme_look *o) {
    reg_refresh();
    const char *tname = reg_eff("Display/Theme", "Dark");
    int t = theme_opt_index(THEME_LIST, tname);
    if (t < 0) t = 0;
    o->idx = t;
    o->p = pals[t];

    const char *aname = reg_eff("Display/Accent", "Holo");
    int a = theme_opt_index(ACCENT_LIST, aname);
    if (a < 0 && !strcasecmp(aname, "Flame")) a = 0;
    o->acc = (a >= 0) ? accents[a] : o->p.def_acc;

    /* Manual #RRGGBB hex overrides */
    uint32_t hex_c;
    if (theme_parse_hex(reg_eff("Manual/AccentHex", ""), &hex_c)) o->acc = hex_c;
    if (theme_parse_hex(reg_eff("Manual/DeskTopHex", ""), &hex_c)) o->p.desk_top = hex_c;
    if (theme_parse_hex(reg_eff("Manual/DeskBotHex", ""), &hex_c)) o->p.desk_bot = hex_c;
    if (theme_parse_hex(reg_eff("Manual/WindowHex", ""), &hex_c)) {
        o->p.win = hex_c;
        o->p.bar = hex_c;
    }
    o->accfg = theme_lum(o->acc) > 145 ? 0x0B1220 : 0xFFFFFF;

    o->radius = reg_eff_int("Display/CornerRadius", t == THEME_CLASSIC ? 2 : 4);
    if (o->radius < 0) o->radius = 0;
    if (o->radius > 16) o->radius = 16;
}
