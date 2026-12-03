/*
 * startmenu.c - the full-screen Start menu.
 *
 * It covers the screen with glass, shows every app as an icon tile, and
 * lets you:
 *   - click a tile to open the app,
 *   - drag an app onto another app to make a folder,
 *   - drag an app onto a folder to put it inside,
 *   - drag things to new positions (reorder), or back to "All apps",
 *   - open a folder and click its name to rename it,
 *   - type to search.
 * The layout is saved to ~/.mg-startmenu after every change, through a
 * temporary file and rename, so a crash never leaves a half-written file.
 * Original code by alxa, MIT licensed.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "gfx.h"
#include "gui_apps.h"
#include "icons.h"
#include "startmenu.h"

#define NAME_SZ   40
#define KIDS_MAX  24
#define ROOT_MAX  48
#define CAT_MAX   64
#define VIEW_MAX  160
#define CELL_W    124
#define CELL_H    112
#define CELL_GAP  10
#define SYS_N     5
#define SYS_W     120
#define SYS_H     84
#define SYS_GAP   14

/* ---------- catalogue: every app the menu can show ---------- */

struct sm_app { char id[NAME_SZ], label[40], icon[24]; int kind; };
static struct sm_app cat[CAT_MAX];
static int ncat;

static void cat_add(const char *id, const char *label, const char *icon, int kind) {
    if (ncat >= CAT_MAX) return;
    struct sm_app *a = &cat[ncat++];
    snprintf(a->id, sizeof a->id, "%s", id);
    snprintf(a->label, sizeof a->label, "%s", label);
    snprintf(a->icon, sizeof a->icon, "%s", icon);
    a->kind = kind;
}

static const struct sm_app *cat_find(const char *id) {
    for (int i = 0; i < ncat; i++) if (!strcmp(cat[i].id, id)) return &cat[i];
    return NULL;
}

/* Known standalone programs get a proper name and icon; others show their file name. */
static const char *program_label(const char *file) {
    if (!strcmp(file, "texteditor")) return "Text Editor";
    return file;
}
static const char *program_icon(const char *file) {
    if (!strcmp(file, "texteditor")) return "texteditor";
    return "executable";
}

/* Built-in apps first, then any executable in the program folders. */
static void cat_scan(void) {
    ncat = 0;
    cat_add("settings", "Settings", "settings", WK_SETTINGS);
    cat_add("registry", "Registry", "registry", WK_REGISTRY);
    cat_add("texteditor", "Text Editor", "texteditor", 0);
    static const char *dirs[] = { "/programs", "/data/programs", NULL };
    for (int d = 0; dirs[d]; d++) {
        DIR *dp = opendir(dirs[d]);
        if (!dp) continue;
        struct dirent *e;
        while ((e = readdir(dp)) != NULL) {
            if (e->d_name[0] == '.' || strlen(e->d_name) >= NAME_SZ || !strcmp(e->d_name, "passwd")) continue;
            char full[320];
            struct stat st;
            snprintf(full, sizeof full, "%s/%s", dirs[d], e->d_name);
            if (stat(full, &st) != 0 || !S_ISREG(st.st_mode) || access(full, X_OK) != 0) continue;
            if (cat_find(e->d_name)) continue;
            cat_add(e->d_name, program_label(e->d_name), program_icon(e->d_name), 0);
        }
        closedir(dp);
    }
}

/* ---------- layout: root items are apps or folders; folders hold apps ---------- */

struct sm_node { int folder; char id[NAME_SZ]; int nkids; char kids[KIDS_MAX][NAME_SZ]; };
static struct sm_node root[ROOT_MAX];
static int nroot;
static char curname[NAME_SZ];      /* open folder name, or "" for All apps */

static int root_app_index(const char *id) {
    for (int i = 0; i < nroot; i++) if (!root[i].folder && !strcmp(root[i].id, id)) return i;
    return -1;
}
static int folder_index(const char *name) {
    for (int i = 0; i < nroot; i++) if (root[i].folder && !strcmp(root[i].id, name)) return i;
    return -1;
}
static int kid_index(const struct sm_node *f, const char *id) {
    for (int j = 0; j < f->nkids; j++) if (!strcmp(f->kids[j], id)) return j;
    return -1;
}
static int present(const char *id) {
    if (root_app_index(id) >= 0) return 1;
    for (int i = 0; i < nroot; i++)
        if (root[i].folder && kid_index(&root[i], id) >= 0) return 1;
    return 0;
}
static void node_remove(int i) {
    memmove(&root[i], &root[i + 1], sizeof root[0] * (size_t)(nroot - i - 1));
    nroot--;
}
static void kid_remove(struct sm_node *f, int j) {
    memmove(f->kids[j], f->kids[j + 1], sizeof f->kids[0] * (size_t)(f->nkids - j - 1));
    f->nkids--;
}
static void root_add_app(const char *id) {
    if (nroot >= ROOT_MAX || present(id)) return;
    memset(&root[nroot], 0, sizeof root[0]);
    snprintf(root[nroot].id, sizeof root[nroot].id, "%s", id);
    nroot++;
}

/* Remove an app from wherever it is. An emptied folder disappears. */
static void remove_app(const char *id) {
    int ri = root_app_index(id);
    if (ri >= 0) { node_remove(ri); return; }
    for (int i = 0; i < nroot; i++) {
        if (!root[i].folder) continue;
        int j = kid_index(&root[i], id);
        if (j < 0) continue;
        kid_remove(&root[i], j);
        if (root[i].nkids == 0) {
            if (!strcmp(curname, root[i].id)) curname[0] = 0;
            node_remove(i);
        }
        return;
    }
}

static void unique_folder_name(char *out, size_t n) {
    snprintf(out, n, "New folder");
    for (int k = 2; folder_index(out) >= 0 && k < 100; k++) snprintf(out, n, "New folder %d", k);
}

static void layout_default(void) {
    nroot = 0;
    root_add_app("settings");
    root_add_app("registry");
    root_add_app("texteditor");
}

static void layout_path(char *out, size_t n) {
    const char *h = getenv("HOME");
    snprintf(out, n, "%s/.mg-startmenu", h && h[0] ? h : "/tmp");
}

static void layout_load(void) {
    char path[300];
    layout_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) { layout_default(); return; }
    nroot = 0;
    int in_folder = -1;
    char line[160];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "app ", 4)) {
            const char *id = line + 4;
            if (!cat_find(id) || present(id)) continue;
            if (in_folder >= 0 && root[in_folder].nkids < KIDS_MAX) {
                snprintf(root[in_folder].kids[root[in_folder].nkids++], NAME_SZ, "%s", id);
            } else if (in_folder < 0) {
                root_add_app(id);
            }
        } else if (!strncmp(line, "folder ", 7) && in_folder < 0 && nroot < ROOT_MAX) {
            char name[NAME_SZ];
            snprintf(name, sizeof name, "%s", line + 7);
            if (!name[0] || folder_index(name) >= 0) unique_folder_name(name, sizeof name);
            memset(&root[nroot], 0, sizeof root[0]);
            root[nroot].folder = 1;
            snprintf(root[nroot].id, sizeof root[nroot].id, "%s", name);
            in_folder = nroot++;
        } else if (!strcmp(line, "end")) {
            in_folder = -1;
        }
    }
    fclose(f);
    /* Keep the file's order, drop empty folders, and add new apps at the end. */
    for (int i = 0; i < nroot; i++)
        if (root[i].folder && root[i].nkids == 0) { node_remove(i); i--; }
    for (int i = 0; i < ncat; i++) if (!present(cat[i].id)) root_add_app(cat[i].id);
}

static void layout_save(void) {
    char path[300], tmp[310];
    layout_path(path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) { ui_toast("Could not save the Start menu: %s", strerror(errno)); return; }
    fprintf(f, "magnesium-startmenu 1\n");
    for (int i = 0; i < nroot; i++) {
        if (root[i].folder) {
            fprintf(f, "folder %s\n", root[i].id);
            for (int j = 0; j < root[i].nkids; j++) fprintf(f, "app %s\n", root[i].kids[j]);
            fprintf(f, "end\n");
        } else {
            fprintf(f, "app %s\n", root[i].id);
        }
    }
    int ok = !ferror(f) && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) < 0) {
        int e = errno ? errno : EIO;
        unlink(tmp);
        ui_toast("Could not save the Start menu: %s", strerror(e));
    }
}

/* ---------- view state ---------- */

enum { SMC_APP = 1, SMC_FOLDER = 2 };
struct sm_cell { int x, y, w, h, kind; char id[NAME_SZ], parent[NAME_SZ]; };

static struct sm_cell cells[VIEW_MAX];
static int ncells;
static int view_flat;              /* search mode: every app, no dragging */
static int scroll_rows;
static char query[32];
static int renaming;
static char rename_buf[NAME_SZ];
static int back_x, back_y, back_w, back_h, back_on;
static int title_x, title_y, title_w;
static int grid_x0, grid_y0, grid_w, grid_y1;
static int sb_x, sb_y, sb_w, sb_h;

/* The press that may become a click or a drag. */
static int press_on, press_active, dragging;
static struct sm_cell press_c;
static int press_x, press_y, drag_x, drag_y;

static int matches(const char *id) {
    if (!query[0]) return 1;
    const struct sm_app *a = cat_find(id);
    return strcasestr(a ? a->label : id, query) != NULL;
}

void startmenu_open(void) {
    cat_scan();
    layout_load();
    curname[0] = 0;
    query[0] = 0;
    renaming = 0;
    press_active = dragging = 0;
    scroll_rows = 0;
}

static void launch_app(const char *id) {
    const struct sm_app *a = cat_find(id);
    if (!a) return;
    if (a->kind) ui_open_app(a->kind, NULL);
    else ui_run_terminal_cmd(a->id);
    ui_start_close();
}

/* ---------- drawing ---------- */

static void draw_app_tile(const struct ui_theme *t, struct sm_cell *c, int hov, int dim) {
    int a = dim ? 60 : (hov ? 200 : 150);
    gfx_rrect_alpha(c->x, c->y, c->w, c->h, 14, hov ? t->sel : t->win, a);
    gfx_rrect_sheen(c->x + 1, c->y + 1, c->w - 2, c->h - 2, 13, c->h * 45 / 100, 0xFFFFFF, hov ? 42 : 24);
    gfx_rrect_outline(c->x, c->y, c->w, c->h, 14, hov ? t->acc : t->border);
    const struct sm_app *ap = cat_find(c->id);
    int ix = c->x + (c->w - 64) / 2, iy = c->y + 12;
    if (!icon_draw(ap ? ap->icon : "app", ix, iy, 64)) {
        char sym[3] = { (char)(c->id[0] ? toupper((unsigned char)c->id[0]) : '?'), 0, 0 };
        gfx_text(ix + 20, iy + 20, sym, t->acc, 1, 2, 40);
    }
    const char *label = ap ? ap->label : c->id;
    int lw = gfx_text_width(label, 1), maxw = c->w - 10;
    gfx_text(c->x + (c->w - (lw < maxw ? lw : maxw)) / 2, c->y + c->h - 24, label,
             dim ? t->muted : t->winfg, 0, 1, maxw);
}

static void draw_folder_tile(const struct ui_theme *t, struct sm_cell *c, int hov, int dim) {
    int a = dim ? 60 : (hov ? 200 : 150);
    gfx_rrect_alpha(c->x, c->y, c->w, c->h, 14, hov ? t->sel : t->win, a);
    gfx_rrect_sheen(c->x + 1, c->y + 1, c->w - 2, c->h - 2, 13, c->h * 45 / 100, 0xFFFFFF, hov ? 42 : 24);
    gfx_rrect_outline(c->x, c->y, c->w, c->h, 14, hov ? t->acc : t->border);
    int ix = c->x + (c->w - 64) / 2, iy = c->y + 12;
    gfx_rrect_alpha(ix, iy, 64, 64, 12, t->acc, 70);
    int idx = folder_index(c->id);
    if (idx >= 0) {
        for (int j = 0; j < root[idx].nkids && j < 4; j++) {
            const struct sm_app *ap = cat_find(root[idx].kids[j]);
            icon_draw(ap ? ap->icon : "app", ix + 4 + (j % 2) * 30, iy + 4 + (j / 2) * 30, 28);
        }
    }
    int lw = gfx_text_width(c->id, 1), maxw = c->w - 10;
    gfx_text(c->x + (c->w - (lw < maxw ? lw : maxw)) / 2, c->y + c->h - 24, c->id,
             dim ? t->muted : t->winfg, 0, 1, maxw);
}

static void add_cell(int kind, const char *id, const char *parent, int x, int y) {
    if (ncells >= VIEW_MAX) return;
    struct sm_cell *c = &cells[ncells++];
    c->x = x; c->y = y; c->w = CELL_W; c->h = CELL_H; c->kind = kind;
    snprintf(c->id, sizeof c->id, "%s", id);
    snprintf(c->parent, sizeof c->parent, "%s", parent ? parent : "");
}

void startmenu_draw(int W, int H) {
    struct ui_theme t;
    ui_get_theme(&t);
    int alpha, blur, sheen;
    ui_glass(&alpha, &blur, &sheen);
    if (alpha < 200) alpha = 200;

    /* Whole-screen glass */
    gfx_glass_panel(0, 0, W, H, 0, t.win, alpha, blur + 4, t.acc, sheen);

    /* Search box */
    sb_w = W < 640 ? W - 40 : 460;
    sb_x = (W - sb_w) / 2; sb_y = 36; sb_h = 38;
    gfx_rrect_alpha(sb_x, sb_y, sb_w, sb_h, 12, t.input_bg, 210);
    gfx_rrect_outline(sb_x, sb_y, sb_w, sb_h, 12, t.acc);
    if (query[0]) {
        gfx_text(sb_x + 16, sb_y + 11, query, t.winfg, 0, 1, sb_w - 32);
        int qw = gfx_text_width(query, 1);
        gfx_rect(sb_x + 16 + qw + 1, sb_y + 10, 2, 18, t.acc);
    } else {
        gfx_text(sb_x + 16, sb_y + 11, "Search apps", t.muted, 0, 1, sb_w - 32);
    }

    /* Title row: All apps, or the open folder (click the name to rename) */
    title_y = 96;
    view_flat = query[0] != 0;
    int fi = curname[0] ? folder_index(curname) : -1;
    if (fi < 0) curname[0] = 0;
    back_on = fi >= 0;
    if (fi >= 0 && !view_flat) {
        back_x = 40; back_y = title_y - 4; back_w = 124; back_h = 30;
        gfx_rrect_alpha(back_x, back_y, back_w, back_h, 8, t.win_alt, 190);
        gfx_rrect_outline(back_x, back_y, back_w, back_h, 8, t.border);
        gfx_text(back_x + 12, back_y + 7, "<  All apps", t.winfg, 0, 1, back_w - 16);
    }
    const char *ttl = view_flat ? "Search results" : (fi >= 0 ? curname : "All apps");
    if (renaming) {
        int rw = gfx_text_width(rename_buf, 2);
        title_w = rw + 60 > 320 ? rw + 60 : 320;
        title_x = (W - title_w) / 2;
        gfx_rrect_alpha(title_x, title_y - 6, title_w, 34, 8, t.input_bg, 220);
        gfx_rrect_outline(title_x, title_y - 6, title_w, 34, 8, t.acc);
        gfx_text((W - rw) / 2, title_y, rename_buf, t.winfg, 1, 2, title_w - 16);
        gfx_rect((W + rw) / 2 + 2, title_y, 2, 24, t.acc);
    } else {
        title_w = gfx_text_width(ttl, 2) + 24;
        title_x = (W - title_w) / 2;
        gfx_text((W - gfx_text_width(ttl, 2)) / 2, title_y, ttl, t.winfg, 1, 2, W - 40);
        if (fi >= 0 && !view_flat) {
            gfx_text((W + gfx_text_width(ttl, 2)) / 2 + 10, title_y + 8, "rename", t.muted, 0, 1, 80);
            title_w += 60;
        }
    }
    if (!renaming && fi >= 0 && !view_flat) {
        ui_hot_add(title_x, title_y - 6, title_w, 34, ACT_SM_TITLE, 0, 0);
    }

    /* Grid geometry */
    int cols = (W - 60) / (CELL_W + CELL_GAP);
    if (cols > 10) cols = 10;
    if (cols < 1) cols = 1;
    grid_w = cols * (CELL_W + CELL_GAP) - CELL_GAP;
    grid_x0 = (W - grid_w) / 2;
    grid_y0 = 160;
    int sys_y = H - SYS_H - 26;
    grid_y1 = sys_y - 16;
    int rows_vis = (grid_y1 - grid_y0) / (CELL_H + CELL_GAP);
    if (rows_vis < 1) rows_vis = 1;

    /* Build the items to show */
    struct { int folder; char id[NAME_SZ], parent[NAME_SZ]; } items[VIEW_MAX];
    int n = 0;
    if (view_flat) {
        for (int i = 0; i < nroot && n < VIEW_MAX; i++) {
            if (root[i].folder) {
                for (int j = 0; j < root[i].nkids && n < VIEW_MAX; j++)
                    if (matches(root[i].kids[j])) {
                        items[n].folder = 0;
                        snprintf(items[n].id, NAME_SZ, "%s", root[i].kids[j]);
                        items[n].parent[0] = 0;
                        n++;
                    }
            } else if (matches(root[i].id)) {
                items[n].folder = 0;
                snprintf(items[n].id, NAME_SZ, "%s", root[i].id);
                items[n].parent[0] = 0;
                n++;
            }
        }
    } else if (fi >= 0) {
        for (int j = 0; j < root[fi].nkids && n < VIEW_MAX; j++) {
            items[n].folder = 0;
            snprintf(items[n].id, NAME_SZ, "%s", root[fi].kids[j]);
            snprintf(items[n].parent, NAME_SZ, "%s", curname);
            n++;
        }
    } else {
        for (int i = 0; i < nroot && n < VIEW_MAX; i++) {
            items[n].folder = root[i].folder;
            snprintf(items[n].id, NAME_SZ, "%s", root[i].id);
            items[n].parent[0] = 0;
            n++;
        }
    }

    int total_rows = (n + cols - 1) / cols;
    if (scroll_rows > total_rows - rows_vis) scroll_rows = total_rows - rows_vis;
    if (scroll_rows < 0) scroll_rows = 0;

    ncells = 0;
    for (int i = 0; i < n; i++) {
        int row = i / cols - scroll_rows, col = i % cols;
        if (row < 0 || row >= rows_vis) continue;
        int x = grid_x0 + col * (CELL_W + CELL_GAP);
        int y = grid_y0 + row * (CELL_H + CELL_GAP);
        add_cell(items[i].folder ? SMC_FOLDER : SMC_APP, items[i].id, items[i].parent, x, y);
    }
    if (n == 0) {
        const char *msg = view_flat ? "No apps match your search." : "No apps yet.";
        gfx_text((W - gfx_text_width(msg, 1)) / 2, grid_y0 + 20, msg, t.muted, 0, 1, W - 40);
    }

    /* Tiles, hotspots and the drop highlight */
    int mx = drag_x, my = drag_y;
    for (int i = 0; i < ncells; i++) {
        struct sm_cell *c = &cells[i];
        int hov = !dragging && ui_hover_in(c->x, c->y, c->w, c->h);
        int src = dragging && !strcmp(c->id, press_c.id) && !strcmp(c->parent, press_c.parent) && c->kind == press_c.kind;
        if (c->kind == SMC_FOLDER) draw_folder_tile(&t, c, hov, src);
        else draw_app_tile(&t, c, hov, src);
        if (dragging && !src && mx >= c->x && mx < c->x + c->w && my >= c->y && my < c->y + c->h)
            gfx_rrect_outline(c->x - 2, c->y - 2, c->w + 4, c->h + 4, 16, t.acc);
        ui_hot_add(c->x, c->y, c->w, c->h, ACT_SM_CELL, i, 0);
    }
    if (dragging && back_on && mx >= back_x && mx < back_x + back_w && my >= back_y && my < back_y + back_h)
        gfx_rrect_outline(back_x - 2, back_y - 2, back_w + 4, back_h + 4, 10, t.acc);
    if (back_on && !view_flat && !renaming) ui_hot_add(back_x, back_y, back_w, back_h, ACT_SM_BACK, 0, 0);

    /* System row */
    static const char *sys_lab[SYS_N] = { "Console", "Show desktop", "Log out", "Restart", "Shut down" };
    static const char *sys_icon[SYS_N] = { "terminal", "desktop", "logout", "restart", "power" };
    int total = SYS_N * SYS_W + (SYS_N - 1) * SYS_GAP;
    int sx = (W - total) / 2;
    for (int i = 0; i < SYS_N; i++) {
        int x = sx + i * (SYS_W + SYS_GAP);
        int hov = ui_hover_in(x, sys_y, SYS_W, SYS_H);
        gfx_rrect_alpha(x, sys_y, SYS_W, SYS_H, 14, hov ? t.sel : t.win, hov ? 200 : 150);
        gfx_rrect_outline(x, sys_y, SYS_W, SYS_H, 14, hov ? t.acc : t.border);
        icon_draw(sys_icon[i], x + (SYS_W - 36) / 2, sys_y + 8, 36);
        int lw = gfx_text_width(sys_lab[i], 1);
        gfx_text(x + (SYS_W - lw) / 2, sys_y + 58, sys_lab[i], t.winfg, 0, 1, SYS_W - 8);
        ui_hot_add(x, sys_y, SYS_W, SYS_H, ACT_SM_SYS, i, 0);
    }

    /* The dragged tile follows the pointer */
    if (dragging) {
        const struct sm_app *ap = press_c.kind == SMC_APP ? cat_find(press_c.id) : NULL;
        if (press_c.kind == SMC_FOLDER) {
            gfx_rrect_alpha(mx - 32, my - 32, 64, 64, 12, t.acc, 150);
        } else if (!icon_draw(ap ? ap->icon : "app", mx - 32, my - 32, 64)) {
            gfx_rrect_alpha(mx - 32, my - 32, 64, 64, 12, t.acc, 150);
        }
    }

    if (!renaming && !view_flat && !dragging)
        gfx_text((W - gfx_text_width("Drag an app onto another app to make a folder", 1)) / 2, 134,
                 "Drag an app onto another app to make a folder", t.muted, 0, 1, W - 40);
}

/* ---------- drop logic ---------- */

static void do_drop(int x, int y) {
    /* Find what the pointer is over. Target kinds: a cell, the back button, or empty grid. */
    const struct sm_cell *t = NULL;
    for (int i = 0; i < ncells && !t; i++) {
        const struct sm_cell *c = &cells[i];
        if (x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h) {
            if (c->kind == press_c.kind && !strcmp(c->id, press_c.id) && !strcmp(c->parent, press_c.parent)) return;
            t = c;
        }
    }
    int on_back = back_on && x >= back_x && x < back_x + back_w && y >= back_y && y < back_y + back_h;
    int on_grid = x >= grid_x0 && x < grid_x0 + grid_w && y >= grid_y0 && y < grid_y1;
    if (!t && !on_back && !on_grid) return;

    int src_in_folder = press_c.parent[0] != 0;
    if (press_c.kind == SMC_FOLDER) {
        /* Folders only move between root positions. */
        if (curname[0]) return;
        if (t) {
            int ti = t->kind == SMC_FOLDER ? folder_index(t->id) : root_app_index(t->id);
            int si = folder_index(press_c.id);
            if (ti < 0 || si < 0 || ti == si) return;
            struct sm_node moved = root[si];
            node_remove(si);
            if (si < ti) ti--;
            memmove(&root[ti + 1], &root[ti], sizeof root[0] * (size_t)(nroot - ti));
            root[ti] = moved;
            nroot++;
        } else {
            struct sm_node moved = root[folder_index(press_c.id)];
            node_remove(folder_index(press_c.id));
            root[nroot] = moved;
            nroot++;
        }
        layout_save();
        return;
    }

    /* An app */
    if (t && t->kind == SMC_FOLDER) {
        /* Into a folder on the root level */
        if (!strcmp(t->id, press_c.parent)) return;
        int fi = folder_index(t->id);
        if (fi < 0 || root[fi].nkids >= KIDS_MAX) return;
        remove_app(press_c.id);
        fi = folder_index(t->id);
        if (fi < 0) return;
        snprintf(root[fi].kids[root[fi].nkids++], NAME_SZ, "%s", press_c.id);
    } else if (t && t->parent[0] == 0) {
        /* Onto a root app: make a new folder holding both */
        if (!strcmp(t->id, press_c.id) || nroot >= ROOT_MAX) return;
        char target[NAME_SZ];
        snprintf(target, sizeof target, "%s", t->id);
        remove_app(press_c.id);
        int ti = root_app_index(target);
        if (ti < 0) return;
        struct sm_node f;
        memset(&f, 0, sizeof f);
        f.folder = 1;
        unique_folder_name(f.id, sizeof f.id);
        snprintf(f.kids[0], NAME_SZ, "%s", target);
        snprintf(f.kids[1], NAME_SZ, "%s", press_c.id);
        f.nkids = 2;
        root[ti] = f;
    } else if (t && t->parent[0]) {
        /* Next to an app inside a folder */
        int fi = folder_index(t->parent);
        if (fi < 0) return;
        if (!strcmp(t->parent, press_c.parent)) {
            int from = kid_index(&root[fi], press_c.id);
            int to = kid_index(&root[fi], t->id);
            if (from < 0 || to < 0 || from == to) return;
            char moved[NAME_SZ];
            snprintf(moved, sizeof moved, "%s", press_c.id);
            kid_remove(&root[fi], from);
            if (from < to) to--;
            memmove(root[fi].kids[to + 1], root[fi].kids[to], sizeof root[fi].kids[0] * (size_t)(root[fi].nkids - to));
            snprintf(root[fi].kids[to], NAME_SZ, "%s", moved);
            root[fi].nkids++;
        } else {
            char before[NAME_SZ];
            snprintf(before, sizeof before, "%s", t->id);
            remove_app(press_c.id);
            fi = folder_index(t->parent);
            if (fi < 0 || root[fi].nkids >= KIDS_MAX) return;
            int at = kid_index(&root[fi], before);
            if (at < 0) at = root[fi].nkids;
            memmove(root[fi].kids[at + 1], root[fi].kids[at], sizeof root[fi].kids[0] * (size_t)(root[fi].nkids - at));
            snprintf(root[fi].kids[at], NAME_SZ, "%s", press_c.id);
            root[fi].nkids++;
        }
    } else if ((on_back || (on_grid && !curname[0])) && src_in_folder) {
        /* Back to All apps, or the empty grid on the root level: move out of the folder */
        remove_app(press_c.id);
        root_add_app(press_c.id);
    } else {
        return;
    }
    if (curname[0] && folder_index(curname) < 0) curname[0] = 0;
    layout_save();
}

/* ---------- mouse and keys ---------- */

void startmenu_hotspot(int act, int a, int b, int mx, int my) {
    (void)b;
    if (act == ACT_SM_CELL) {
        if (a < 0 || a >= ncells) return;
        press_c = cells[a];
        press_on = a;
        press_active = 1;
        dragging = 0;
        press_x = drag_x = mx;
        press_y = drag_y = my;
        return;
    }
    if (act == ACT_SM_BACK) { curname[0] = 0; renaming = 0; scroll_rows = 0; return; }
    if (act == ACT_SM_TITLE) {
        if (curname[0]) { renaming = 1; snprintf(rename_buf, sizeof rename_buf, "%s", curname); }
        return;
    }
    if (act == ACT_SM_SYS) { ui_system_action(a); return; }
}

static void commit_rename(void) {
    renaming = 0;
    if (!curname[0]) return;
    char nn[NAME_SZ];
    snprintf(nn, sizeof nn, "%s", rename_buf);
    while (nn[0] == ' ') memmove(nn, nn + 1, strlen(nn));
    size_t len = strlen(nn);
    while (len && nn[len - 1] == ' ') nn[--len] = 0;
    if (!nn[0] || !strcmp(nn, curname)) return;
    if (folder_index(nn) >= 0) { ui_toast("A folder called \"%s\" already exists", nn); return; }
    int fi = folder_index(curname);
    if (fi < 0) return;
    snprintf(root[fi].id, sizeof root[fi].id, "%s", nn);
    snprintf(curname, sizeof curname, "%s", nn);
    layout_save();
}

int startmenu_mouse(const struct gfx_mouse *m) {
    if (m->kind == GM_WHEEL) {
        scroll_rows += m->wheel;
        if (scroll_rows < 0) scroll_rows = 0;
        return 1;
    }
    if (m->kind == GM_MOVE && press_active && (m->buttons_down & 1)) {
        drag_x = m->x; drag_y = m->y;
        if (!dragging && !view_flat) {
            int dx = m->x - press_x, dy = m->y - press_y;
            if (dx * dx + dy * dy > 64) dragging = 1;
        }
        return 1;
    }
    if (m->kind == GM_RELEASE && press_active) {
        if (dragging) {
            do_drop(m->x, m->y);
        } else if (press_c.kind == SMC_APP) {
            launch_app(press_c.id);
        } else if (press_c.kind == SMC_FOLDER) {
            snprintf(curname, sizeof curname, "%s", press_c.id);
            renaming = 0;
            scroll_rows = 0;
        }
        press_active = 0;
        dragging = 0;
        return 1;
    }
    return 0;
}

static int first_match(char *out) {
    for (int i = 0; i < nroot; i++) {
        if (root[i].folder) {
            for (int j = 0; j < root[i].nkids; j++)
                if (matches(root[i].kids[j])) { snprintf(out, NAME_SZ, "%s", root[i].kids[j]); return 1; }
        } else if (matches(root[i].id)) {
            snprintf(out, NAME_SZ, "%s", root[i].id);
            return 1;
        }
    }
    return 0;
}

int startmenu_key(int k) {
    if (renaming) {
        if (k == 27) { renaming = 0; return 1; }
        if (k == 13) { commit_rename(); return 1; }
        if (k == 8 || k == 127) { size_t l = strlen(rename_buf); if (l) rename_buf[l - 1] = 0; return 1; }
        if (k >= 32 && k < 127 && strlen(rename_buf) < NAME_SZ - 1) {
            size_t l = strlen(rename_buf);
            rename_buf[l] = (char)k; rename_buf[l + 1] = 0;
        }
        return 1;
    }
    if (k == 27) {
        if (query[0]) query[0] = 0;
        else if (curname[0]) { curname[0] = 0; scroll_rows = 0; }
        else ui_start_close();
        return 1;
    }
    if (k == 13) {
        char id[NAME_SZ];
        if (query[0] && first_match(id)) launch_app(id);
        return 1;
    }
    if (k == 8 || k == 127) {
        size_t l = strlen(query);
        if (l) query[l - 1] = 0;
        scroll_rows = 0;
        return 1;
    }
    if (k >= 32 && k < 127 && strlen(query) < sizeof query - 1) {
        size_t l = strlen(query);
        query[l] = (char)k; query[l + 1] = 0;
        scroll_rows = 0;
        return 1;
    }
    return 0;
}
