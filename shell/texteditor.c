/*
 * texteditor.c - the built-in Text Editor.
 *
 * A plain-text editor with a line buffer, a caret, mouse selection, Ctrl+A,
 * Ctrl+C/X/V (an internal clipboard), Ctrl+N/O/S, line numbers, and an
 * in-window Open / Save As prompt. Files are saved atomically: the text is
 * written to <name>.tmp, flushed to disk, then renamed over the old file.
 * Original code by alxa, MIT licensed.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "gfx.h"
#include "gui_apps.h"
#include "texteditor.h"

#define ROW_H    16        /* one 8x16 text row */
#define COL_W    8         /* one character cell */
#define STATUS_H 24
#define MAX_FILE (4u * 1024u * 1024u)

struct tline { char *s; int n, cap; };

static struct tline *ln;
static int nln, capln;
static int cl, cc;                 /* caret: line, byte column */
static int al, ac, sel;            /* selection anchor; sel=1 when a range exists */
static int top, left_col;          /* first visible line and column */
static int follow = 1;             /* keep the caret visible on the next draw */
static int rows_last = 20;
static char file[256];
static int dirty, warned, inited;
static char msg[160];
static char *clip; static int cliplen;
static int prompt_mode;           /* 0 none, 1 open, 2 save as */
static char pbuf[256]; static int plen;
static int dragging;
static int bx, by, bw, bh, textx;  /* body geometry from the last draw */

/* ---------- line buffer ---------- */

static void line_reserve(struct tline *l, int need) {
    if (need + 1 <= l->cap) return;
    int nc = l->cap ? l->cap : 32;
    while (nc < need + 1) nc *= 2;
    char *p = realloc(l->s, (size_t)nc);
    if (!p) return;
    l->s = p;
    l->cap = nc;
}

static void lines_reserve(int need) {
    if (need <= capln) return;
    int nc = capln ? capln : 64;
    while (nc < need) nc *= 2;
    struct tline *p = realloc(ln, sizeof *ln * (size_t)nc);
    if (!p) return;
    memset(p + capln, 0, sizeof *p * (size_t)(nc - capln));
    ln = p;
    capln = nc;
}

static void insert_line(int idx) {
    lines_reserve(nln + 1);
    memmove(&ln[idx + 1], &ln[idx], sizeof *ln * (size_t)(nln - idx));
    memset(&ln[idx], 0, sizeof *ln);
    nln++;
    line_reserve(&ln[idx], 0);
    if (ln[idx].s) ln[idx].s[0] = 0;
}

static void remove_line(int idx) {
    free(ln[idx].s);
    memmove(&ln[idx], &ln[idx + 1], sizeof *ln * (size_t)(nln - idx - 1));
    nln--;
    memset(&ln[nln], 0, sizeof *ln);
}

static void doc_reset(void) {
    for (int i = 0; i < nln; i++) free(ln[i].s);
    nln = 0;
    insert_line(0);
    cl = cc = 0;
    al = ac = sel = 0;
    top = left_col = 0;
    dirty = 0;
    follow = 1;
}

static void ins_char(int ch) {
    struct tline *l = &ln[cl];
    line_reserve(l, l->n + 1);
    if (!l->s) return;
    memmove(l->s + cc + 1, l->s + cc, (size_t)(l->n - cc));
    l->s[cc] = (char)ch;
    l->n++;
    l->s[l->n] = 0;
    cc++;
    dirty = 1;
}

static void split_line(void) {
    struct tline *l = &ln[cl];
    insert_line(cl + 1);
    l = &ln[cl];                       /* insert_line may move the array */
    int tail = l->n - cc;
    line_reserve(&ln[cl + 1], tail);
    memcpy(ln[cl + 1].s, l->s + cc, (size_t)tail);
    ln[cl + 1].n = tail;
    ln[cl + 1].s[tail] = 0;
    l->n = cc;
    l->s[cc] = 0;
    cl++;
    cc = 0;
    dirty = 1;
}

static void join_with_next(int idx) {
    struct tline *a = &ln[idx], *b = &ln[idx + 1];
    line_reserve(a, a->n + b->n);
    if (!a->s) return;
    memcpy(a->s + a->n, b->s, (size_t)b->n);
    a->n += b->n;
    a->s[a->n] = 0;
    remove_line(idx + 1);
    dirty = 1;
}

/* ---------- selection ---------- */

static int sel_bounds(int *l0, int *c0, int *l1, int *c1) {
    if (!sel) return 0;
    if (al < cl || (al == cl && ac < cc)) {
        *l0 = al; *c0 = ac; *l1 = cl; *c1 = cc;
    } else {
        *l0 = cl; *c0 = cc; *l1 = al; *c1 = ac;
    }
    return !(*l0 == *l1 && *c0 == *c1);
}

static void sel_delete(void) {
    int l0, c0, l1, c1;
    if (!sel_bounds(&l0, &c0, &l1, &c1)) { sel = 0; return; }
    sel = 0;
    if (l0 == l1) {
        struct tline *l = &ln[l0];
        memmove(l->s + c0, l->s + c1, (size_t)(l->n - c1));
        l->n -= c1 - c0;
        l->s[l->n] = 0;
    } else {
        struct tline *a = &ln[l0];
        struct tline *b = &ln[l1];
        int tail = b->n - c1;
        a->n = c0;
        line_reserve(a, a->n + tail);
        if (a->s) {
            memcpy(a->s + a->n, b->s + c1, (size_t)tail);
            a->n += tail;
            a->s[a->n] = 0;
        }
        for (int i = l1; i > l0; i--) remove_line(i);
    }
    cl = l0; cc = c0;
    dirty = 1;
}

static char *sel_text(int *outlen) {
    int l0, c0, l1, c1;
    *outlen = 0;
    if (!sel_bounds(&l0, &c0, &l1, &c1)) return NULL;
    size_t total = 1;
    for (int i = l0; i <= l1; i++) total += (size_t)ln[i].n + 1;
    char *out = malloc(total);
    if (!out) return NULL;
    int p = 0;
    for (int i = l0; i <= l1; i++) {
        int s = i == l0 ? c0 : 0, e = i == l1 ? c1 : ln[i].n;
        if (e > s) { memcpy(out + p, ln[i].s + s, (size_t)(e - s)); p += e - s; }
        if (i != l1) out[p++] = '\n';
    }
    out[p] = 0;
    *outlen = p;
    return out;
}

static void insert_text(const char *s, int len) {
    for (int i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '\r') continue;
        if (ch == '\n') split_line();
        else if (ch == 0) ins_char(' ');
        else ins_char(ch);
    }
}

/* ---------- files ---------- */

static int doc_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    /* Read one byte past the limit so oversized files are rejected, not
     * silently truncated. Do not touch the current document until the read
     * has completed successfully. */
    char *buf = malloc((size_t)MAX_FILE + 1);
    if (!buf) {
        int e = errno ? errno : ENOMEM;
        fclose(f);
        errno = e;
        return -1;
    }

    errno = 0;
    size_t n = fread(buf, 1, (size_t)MAX_FILE + 1, f);
    int read_error = ferror(f);
    int e = errno;
    if (fclose(f) != 0 && !read_error) {
        read_error = 1;
        e = errno;
    }
    if (read_error) {
        free(buf);
        errno = e ? e : EIO;
        return -1;
    }
    if (n > MAX_FILE) {
        free(buf);
        errno = EFBIG;
        return -1;
    }

    doc_reset();
    insert_text(buf, (int)n);
    free(buf);
    /* The caret starts at the top, and the file is clean. */
    cl = cc = 0;
    dirty = 0;
    return 0;
}

static int doc_save(const char *path) {
    char tmp[300];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    for (int i = 0; i < nln; i++) {
        if (i && fputc('\n', f) == EOF) break;
        if (ln[i].n && fwrite(ln[i].s, 1, (size_t)ln[i].n, f) != (size_t)ln[i].n) break;
    }
    int ok = !ferror(f) && fflush(f) == 0 && fsync(fileno(f)) == 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) < 0) {
        int e = errno ? errno : EIO;
        unlink(tmp);
        errno = e;
        return -1;
    }
    dirty = 0;
    return 0;
}

static const char *home_dir(void) {
    const char *h = getenv("HOME");
    return h && h[0] ? h : "/tmp";
}

static const char *base_name(const char *p) {
    const char *b = strrchr(p, '/');
    return b ? b + 1 : p;
}

static void do_save(void) {
    if (!file[0]) {
        prompt_mode = 2;
        snprintf(pbuf, sizeof pbuf, "%s/untitled.txt", home_dir());
        plen = (int)strlen(pbuf);
        return;
    }
    if (doc_save(file) == 0) snprintf(msg, sizeof msg, "Saved %s", base_name(file));
    else snprintf(msg, sizeof msg, "Save failed: %s", strerror(errno));
}

/* Returns 1 when the current document may be replaced. */
static int replace_ok(void) {
    if (!dirty) return 1;
    if (warned) { warned = 0; return 1; }
    warned = 1;
    snprintf(msg, sizeof msg, "Unsaved changes. Save first (Ctrl+S), or repeat to discard.");
    return 0;
}

static void open_prompt(void) {
    prompt_mode = 1;
    snprintf(pbuf, sizeof pbuf, "%s/", home_dir());
    plen = (int)strlen(pbuf);
}

static void prompt_commit(void) {
    if (plen <= 0) { prompt_mode = 0; return; }
    pbuf[plen] = 0;
    if (prompt_mode == 1) {
        if (doc_load(pbuf) == 0) {
            snprintf(file, sizeof file, "%s", pbuf);
            warned = 0;
            snprintf(msg, sizeof msg, "Opened %s", base_name(file));
        } else {
            int e = errno;
            if (e == ENOENT) {
                /* A missing file opens as a new document with that name. */
                doc_reset();
                snprintf(file, sizeof file, "%s", pbuf);
                snprintf(msg, sizeof msg, "New file %s", base_name(file));
            } else {
                /* Keep the current document on permission, I/O or size errors. */
                snprintf(msg, sizeof msg, "Open failed: %s", strerror(e));
            }
        }
    } else if (prompt_mode == 2) {
        snprintf(file, sizeof file, "%s", pbuf);
        if (doc_save(file) == 0) snprintf(msg, sizeof msg, "Saved %s", base_name(file));
        else snprintf(msg, sizeof msg, "Save failed: %s", strerror(errno));
    }
    prompt_mode = 0;
    follow = 1;
}

/* ---------- public API ---------- */

static void ensure_init(void) {
    if (inited) return;
    inited = 1;
    doc_reset();
}

void texted_open(const char *path) {
    ensure_init();
    if (!path || !path[0]) {
        if (!replace_ok()) return;
        doc_reset();
        file[0] = 0;
        warned = 0;
        msg[0] = 0;
        return;
    }
    if (dirty && strcmp(file, path) != 0 && !replace_ok()) return;
    warned = 0;
    if (doc_load(path) == 0) {
        snprintf(file, sizeof file, "%s", path);
        snprintf(msg, sizeof msg, "Opened %s", base_name(path));
    } else {
        int e = errno;
        if (e == ENOENT) {
            doc_reset();
            snprintf(file, sizeof file, "%s", path);
            snprintf(msg, sizeof msg, "New file %s", base_name(path));
        } else {
            /* Failed opens must not discard the buffer or change its filename. */
            snprintf(msg, sizeof msg, "Open failed: %s", strerror(e));
        }
    }
    follow = 1;
}

void texted_title(char *out, size_t n) {
    ensure_init();
    if (file[0]) snprintf(out, n, "Text Editor - %s%s", base_name(file), dirty ? "*" : "");
    else snprintf(out, n, "Text Editor - Untitled%s", dirty ? "*" : "");
}

static int digits(int v) {
    int d = 1;
    while (v >= 10) { v /= 10; d++; }
    return d;
}

void texted_draw(int x, int y, int cw, int ch, int active) {
    ensure_init();
    struct ui_theme t;
    ui_get_theme(&t);
    bx = x; by = y; bw = cw;
    bh = ch - STATUS_H;
    if (bh < ROW_H) bh = ROW_H;

    int gw = digits(nln) * COL_W + 16;
    textx = bx + gw + 6;
    int rows = bh / ROW_H;
    if (rows < 1) rows = 1;
    rows_last = rows;
    int cols = (bw - gw - 16) / COL_W;
    if (cols < 4) cols = 4;

    /* Keep the caret in view after edits and moves; wheel scrolling leaves it alone. */
    if (follow) {
        if (cl < top) top = cl;
        if (cl >= top + rows) top = cl - rows + 1;
        if (cc < left_col) left_col = cc;
        if (cc >= left_col + cols) left_col = cc - cols + 1;
        if (left_col < 0) left_col = 0;
        follow = 0;
    }
    if (top > nln - 1) top = nln - 1;
    if (top < 0) top = 0;

    gfx_rect_alpha(bx, by, bw, bh, t.input_bg, active ? 200 : 170);
    gfx_rect_alpha(bx, by, gw, bh, t.win_alt, 230);
    gfx_vline(bx + gw, by, bh, t.border);
    ui_hot_add(bx, by, bw, bh, ACT_TE_BODY, 0, 0);

    int l0, c0, l1, c1;
    int has = sel_bounds(&l0, &c0, &l1, &c1);

    for (int r = 0; r < rows; r++) {
        int li = top + r;
        if (li >= nln) break;
        int py = by + r * ROW_H;
        if (li == cl && active && !prompt_mode)
            gfx_rect_alpha(textx - 4, py, bw - (textx - bx) - 2, ROW_H, t.sel, 70);

        char num[16];
        snprintf(num, sizeof num, "%d", li + 1);
        int nw = gfx_text_width(num, 1);
        gfx_text(bx + gw - 8 - nw, py, num, li == cl ? t.winfg : t.muted, 0, 1, gw);

        if (has && li >= l0 && li <= l1) {
            int s = li == l0 ? c0 : 0;
            int e = li == l1 ? c1 : ln[li].n + 1;   /* +1 shows the newline */
            if (s < left_col) s = left_col;
            if (e > left_col + cols) e = left_col + cols;
            if (e > s) gfx_rect_alpha(textx + (s - left_col) * COL_W, py, (e - s) * COL_W, ROW_H, t.acc, 110);
        }

        struct tline *l = &ln[li];
        if (l->n > left_col) {
            int len = l->n - left_col;
            if (len > cols) len = cols;
            char seg[512];
            if (len > (int)sizeof seg - 1) len = sizeof seg - 1;
            memcpy(seg, l->s + left_col, (size_t)len);
            seg[len] = 0;
            gfx_text(textx, py, seg, t.winfg, 0, 1, bw - (textx - bx) - 4);
        }
    }

    if (active && !prompt_mode) {
        int r = cl - top;
        if (r >= 0 && r < rows)
            gfx_rect(textx + (cc - left_col) * COL_W, by + r * ROW_H + 1, 2, ROW_H - 2, t.acc);
    }

    /* Status line, or the Open / Save As prompt. */
    int sy = by + bh;
    gfx_rect_alpha(bx, sy, bw, STATUS_H, t.win_alt, 235);
    gfx_hline(bx, sy, bw, t.border);
    if (prompt_mode) {
        const char *lab = prompt_mode == 1 ? "Open file:" : "Save as:";
        gfx_text(bx + 10, sy + 4, lab, t.muted, 0, 1, 90);
        int px = bx + 100;
        gfx_text(px, sy + 4, pbuf, t.winfg, 0, 1, bw - 260);
        int pw = gfx_text_width(pbuf, 1);
        if (active) gfx_rect(px + (pw < bw - 260 ? pw : bw - 260) + 1, sy + 4, 2, 16, t.acc);
        gfx_text(bx + bw - 150, sy + 4, "Enter ok  \xc2\xb7  Esc cancel", t.muted, 0, 1, 146);
    } else {
        char st[256];
        snprintf(st, sizeof st, "Ln %d, Col %d  \xc2\xb7  %s",
                 cl + 1, cc + 1, msg[0] ? msg : "Ctrl+S save  \xc2\xb7  Ctrl+O open  \xc2\xb7  Ctrl+N new");
        gfx_text(bx + 10, sy + 4, st, t.muted, 0, 1, bw - 20);
    }
}

void texted_press(int mx, int my) {
    if (prompt_mode) return;
    int li = top + (my - by) / ROW_H;
    if (li < 0) li = 0;
    if (li >= nln) li = nln - 1;
    int col = left_col + (mx - textx + COL_W / 2) / COL_W;
    if (col < 0) col = 0;
    if (col > ln[li].n) col = ln[li].n;
    cl = li; cc = col;
    al = cl; ac = cc; sel = 0;
    dragging = 1;
    follow = 1;
}

int texted_drag(int mx, int my, int released) {
    if (!dragging) return 0;
    int li = top + (my - by) / ROW_H;
    if (li < 0) li = 0;
    if (li >= nln) li = nln - 1;
    int col = left_col + (mx - textx + COL_W / 2) / COL_W;
    if (col < 0) col = 0;
    if (col > ln[li].n) col = ln[li].n;
    cl = li; cc = col;
    sel = !(al == cl && ac == cc);
    if (released) dragging = 0;
    follow = 1;
    return 1;
}

void texted_wheel(int d) {
    top -= d * 3;
    if (top < 0) top = 0;
    if (top > nln - 1) top = nln - 1;
    follow = 0;
}

static void move_caret(int nl, int nc) {
    cl = nl < 0 ? 0 : nl >= nln ? nln - 1 : nl;
    cc = nc < 0 ? 0 : nc > ln[cl].n ? ln[cl].n : nc;
    sel = 0;
    follow = 1;
}

static void select_all(void) {
    al = 0; ac = 0;
    cl = nln - 1; cc = ln[cl].n;
    sel = !(al == cl && ac == cc);
    follow = 1;
}

static void copy_sel(int cut) {
    int n = 0;
    char *t = sel_text(&n);
    if (!t) { snprintf(msg, sizeof msg, "Nothing selected"); return; }
    free(clip);
    clip = t;
    cliplen = n;
    if (cut) sel_delete();
    snprintf(msg, sizeof msg, cut ? "Cut %d bytes" : "Copied %d bytes", n);
}

static void paste(void) {
    if (!clip || !cliplen) { snprintf(msg, sizeof msg, "Clipboard is empty"); return; }
    sel_delete();
    insert_text(clip, cliplen);
    follow = 1;
}

static void prompt_key(int k) {
    if (k == 27) { prompt_mode = 0; return; }
    if (k == 13) { prompt_commit(); return; }
    if (k == 8 || k == 127) { if (plen > 0) pbuf[--plen] = 0; return; }
    if (k >= 32 && k < 256 && plen < (int)sizeof pbuf - 1) {
        pbuf[plen++] = (char)k;
        pbuf[plen] = 0;
    }
}

void texted_key(int k) {
    ensure_init();
    if (prompt_mode) { prompt_key(k); return; }
    msg[0] = 0;
    if (k < 32 && k != 8 && k != 9 && k != 13 && k != 27) {
        switch (k) {
        case 1:  select_all(); return;                          /* Ctrl+A */
        case 3:  copy_sel(0); return;                           /* Ctrl+C */
        case 24: copy_sel(1); return;                           /* Ctrl+X */
        case 22: paste(); return;                               /* Ctrl+V */
        case 19: do_save(); return;                             /* Ctrl+S */
        case 15: if (replace_ok()) open_prompt(); return;       /* Ctrl+O */
        case 14: if (replace_ok()) { doc_reset(); file[0] = 0; msg[0] = 0; } return; /* Ctrl+N */
        default: return;
        }
    }
    switch (k) {
    case 13:
        sel_delete();
        split_line();
        follow = 1;
        return;
    case 8: case 127:
        if (sel) { sel_delete(); break; }
        if (cc > 0) {
            struct tline *l = &ln[cl];
            memmove(l->s + cc - 1, l->s + cc, (size_t)(l->n - cc));
            l->n--; cc--;
            l->s[l->n] = 0;
            dirty = 1;
        } else if (cl > 0) {
            int prev = ln[cl - 1].n;
            join_with_next(cl - 1);
            cl--; cc = prev;
        }
        break;
    case GK_DEL:
        if (sel) { sel_delete(); break; }
        if (cc < ln[cl].n) {
            struct tline *l = &ln[cl];
            memmove(l->s + cc, l->s + cc + 1, (size_t)(l->n - cc - 1));
            l->n--;
            l->s[l->n] = 0;
            dirty = 1;
        } else if (cl + 1 < nln) join_with_next(cl);
        break;
    case 9:
        sel_delete();
        for (int i = 0; i < 4; i++) ins_char(' ');
        break;
    case GK_LEFT: {
        int l0, c0, l1, c1;
        if (sel_bounds(&l0, &c0, &l1, &c1)) { move_caret(l0, c0); return; }
        if (cc > 0) move_caret(cl, cc - 1);
        else if (cl > 0) move_caret(cl - 1, ln[cl - 1].n);
        return;
    }
    case GK_RIGHT: {
        int l0, c0, l1, c1;
        if (sel_bounds(&l0, &c0, &l1, &c1)) { move_caret(l1, c1); return; }
        if (cc < ln[cl].n) move_caret(cl, cc + 1);
        else if (cl + 1 < nln) move_caret(cl + 1, 0);
        return;
    }
    case GK_UP:    move_caret(cl - 1, cc); return;
    case GK_DOWN:  move_caret(cl + 1, cc); return;
    case GK_HOME:  move_caret(cl, 0); return;
    case GK_END:   move_caret(cl, ln[cl].n); return;
    case GK_PGUP:  move_caret(cl - rows_last, cc); return;
    case GK_PGDN:  move_caret(cl + rows_last, cc); return;
    default:
        if (k >= 32 && k < 256) {
            sel_delete();
            ins_char(k);
        } else {
            return;
        }
        break;
    }
    sel = 0;
    follow = 1;
}

int texted_menu(int m, int i) {
    ensure_init();
    if (m == 0) {
        switch (i) {
        case 0:
            if (replace_ok()) { doc_reset(); file[0] = 0; msg[0] = 0; }
            break;
        case 1: if (replace_ok()) open_prompt(); break;
        case 2: do_save(); break;
        case 3:
            prompt_mode = 2;
            if (file[0]) snprintf(pbuf, sizeof pbuf, "%s", file);
            else snprintf(pbuf, sizeof pbuf, "%s/untitled.txt", home_dir());
            plen = (int)strlen(pbuf);
            break;
        default:
            return 1;
        }
        return 0;
    }
    switch (i) {
    case 0: select_all(); break;
    case 1: copy_sel(1); break;
    case 2: copy_sel(0); break;
    case 3: paste(); break;
    }
    return 0;
}

int texted_close_ok(void) {
    ensure_init();
    return replace_ok();
}
