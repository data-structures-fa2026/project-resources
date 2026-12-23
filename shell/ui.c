/* ui.c — draws the player into a grid of cells and turns key presses into engine calls.
 * Truecolor ANSI, UTF-8 box drawing, no libraries. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "audio.h"
#include "ui.h"

typedef struct { uint32_t ch, fg, bg; uint8_t at; } Cell;
enum { AT_BOLD = 1 };

/* ───────────── themes ───────────── */
typedef struct { const char *name; uint32_t bg, bar, border, text, dim, accent, pink, sel, warn, err, dark; } Theme;
static const Theme THEMES[] = {
    { "mint",    0x13131b, 0x0d0d13, 0x39394f, 0xd8d8e6, 0x7b7b97, 0x5ee0c0, 0xe36fc0, 0x2a2a44, 0xf0b45f, 0xf47474, 0x0d0d13 },
    { "ocean",   0x0f1722, 0x0a101a, 0x2b3d55, 0xd6e4f5, 0x6f87a6, 0x4db8ff, 0xff8fb1, 0x1d3048, 0xffcf6b, 0xff6b6b, 0x0a101a },
    { "amber",   0x1a1410, 0x120d09, 0x4a3a2a, 0xf0e2cc, 0x9a8466, 0xffb347, 0xff7a59, 0x33261a, 0xffd166, 0xff5d5d, 0x120d09 },
    { "sakura",  0x1c1620, 0x140f18, 0x4a3a55, 0xf0e0ee, 0x9a7f98, 0xff9ecb, 0xb69cff, 0x33263d, 0xffd28a, 0xff6b8a, 0x140f18 },
    { "dracula", 0x282a36, 0x1e1f29, 0x44475a, 0xf8f8f2, 0x7a7f9d, 0xbd93f9, 0xff79c6, 0x3a3d52, 0xf1fa8c, 0xff5555, 0x1e1f29 },
    { "nord",    0x2e3440, 0x252a33, 0x434c5e, 0xe5e9f0, 0x7b88a1, 0x88c0d0, 0xb48ead, 0x3b4252, 0xebcb8b, 0xbf616a, 0x252a33 },
    { "cyberpunk", 0x100b1f, 0x090615, 0x49306b, 0xf5eaff, 0x9980b9, 0x00f5ff, 0xff2bd6, 0x26183f, 0xffe66d, 0xff4466, 0x090615 },
    { "crimson",   0x180d10, 0x0f070a, 0x4d2630, 0xf3e1e1, 0xa7838a, 0xe8465c, 0xe9b872, 0x30181e, 0xf5c76a, 0xff8f8f, 0x0f070a },
    { "lagoon",    0x08262b, 0x041a1e, 0x1f5159, 0xdff3ee, 0x7fa9a8, 0xff7b66, 0xf2d98d, 0x0f3a41, 0xffd166, 0xff5d73, 0x041a1e },
    { "moss",      0x161a11, 0x0e110a, 0x3d4a2a, 0xe7ead6, 0x97a07c, 0xb4d455, 0xe08f5f, 0x252d19, 0xf0c25a, 0xf0716a, 0x0e110a },
    { "graphite",  0x171717, 0x0f0f0f, 0x3f3f3f, 0xe6e6e6, 0x8a8a8a, 0xffffff, 0xa8a8a8, 0x2b2b2b, 0xe0c36a, 0xf07575, 0x0f0f0f },
    { "contrast",  0x000000, 0x0a0a0a, 0x8a8a8a, 0xffffff, 0xb8b8b8, 0xffe600, 0x00e5ff, 0x262626, 0xffb000, 0xff5252, 0x000000 },
    { "paper",   0xf6f3ea, 0xe6e1d3, 0xc9c2ad, 0x2b2a33, 0x8a8678, 0x1f8a70, 0xc2417d, 0xdcd6c2, 0xb8741a, 0xc23b3b, 0xf6f3ea },
    { "daylight",  0xf5f7fb, 0xe3e8f1, 0xbcc6d8, 0x1f2733, 0x5b677c, 0x2563eb, 0xd9541e, 0xdbe4f5, 0x9a5700, 0xc62828, 0xf5f7fb },
};
#define NTHEMES ((int)(sizeof THEMES / sizeof THEMES[0]))
static const Theme *T = &THEMES[0];
#define C_BG     (T->bg)
#define C_BAR    (T->bar)
#define C_BORDER (T->border)
#define C_TEXT   (T->text)
#define C_DIM    (T->dim)
#define C_ACCENT (T->accent)
#define C_PINK   (T->pink)
#define C_SEL    (T->sel)
#define C_WARN   (T->warn)
#define C_ERR    (T->err)
#define C_DARK   (T->dark)
static uint32_t mix(uint32_t a, uint32_t b) { return (((a >> 16 & 255) + (b >> 16 & 255)) / 2) << 16 | (((a >> 8 & 255) + (b >> 8 & 255)) / 2) << 8 | (((a & 255) + (b & 255)) / 2); }
#define SEL_BG(focused) ((focused) ? C_SEL : mix(C_BG, C_SEL))

static const int SPEEDS[] = { 1, 2, 4, 8, 16, 32, 64 };
#define NSPEEDS ((int)(sizeof SPEEDS / sizeof SPEEDS[0]))
static const char *TAB_NAMES[TAB_COUNT] = { "Library", "Browse", "Playlist", "Top 25", "X-ray" };

struct UI {
    Engine *e;
    int cols, rows, full;
    Cell *grid, *prev;
    int tab, cur[TAB_COUNT], top[TAB_COUNT];
    int focus_q, qcur, qtop, list_h, queue_h;
    int searching, cmd, confirm; char search[64];
    int help, speed, quit;
    unsigned seq; int msg_age; char msg[112];
};

/* ───────────── cell grid primitives ───────────── */

static Cell *cell(UI *u, int x, int y) { return (x < 0 || y < 0 || x >= u->cols || y >= u->rows) ? NULL : &u->grid[y * u->cols + x]; }
static void setc(UI *u, int x, int y, uint32_t ch, uint32_t fg, uint32_t bg, int at) { Cell *c = cell(u, x, y); if (c) *c = (Cell){ ch, fg, bg, (uint8_t)at }; }
static void fill(UI *u, int x, int y, int w, int h, uint32_t bg) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) setc(u, x + i, y + j, ' ', C_TEXT, bg, 0); }

static uint32_t dec(const char **ps) {                      /* one UTF-8 code point */
    const unsigned char *s = (const unsigned char *)*ps; uint32_t c = *s++;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (n) c &= (0x3Fu >> n);
    while (n-- && (*s & 0xC0) == 0x80) c = (c << 6) | (*s++ & 0x3F);
    *ps = (const char *)s;
    return c;
}
/* How many terminal columns does a code point take? 0 = combining / invisible, 2 = CJK and emoji, else 1.
 * Getting this wrong is what shifts the rest of a line: the terminal and our grid disagree about where we are. */
static int cpw(uint32_t c) {
    if (c < 0x300) return 1;
    if ((c >= 0x300 && c <= 0x36F) || (c >= 0x483 && c <= 0x489) || (c >= 0x591 && c <= 0x5BD) || (c >= 0x610 && c <= 0x61A) ||
        (c >= 0x64B && c <= 0x65F) || c == 0x670 || (c >= 0x6D6 && c <= 0x6DC) || (c >= 0x200B && c <= 0x200F) ||
        (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x2064) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF) return 0;
    if ((c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0xA4CF) || (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) ||
        (c >= 0xFE30 && c <= 0xFE6F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1FAFF) ||
        (c >= 0x20000 && c <= 0x3FFFD)) return 2;
    return 1;
}
static int uw(const char *s) { int n = 0; while (*s) n += cpw(dec(&s)); return n; }

/* Draw text into at most maxw columns. A wide character takes two cells (the second one is a ch==0 placeholder). */
static int put(UI *u, int x, int y, int maxw, uint32_t fg, uint32_t bg, int at, const char *s) {
    int n = 0;
    while (*s) {
        uint32_t c = dec(&s); int w = cpw(c);
        if (!w) continue;
        if (n + w > maxw) break;
        setc(u, x + n, y, c, fg, bg, at);
        if (w == 2) setc(u, x + n + 1, y, 0, fg, bg, at);
        n += w;
    }
    return n;
}
/* Fit text into EXACTLY w columns: pad with spaces, or cut and end with "..." (the dots are counted inside w). */
static void fit(UI *u, int x, int y, int w, uint32_t fg, uint32_t bg, int at, const char *s, int right) {
    if (w <= 0) return;
    for (int i = 0; i < w; i++) setc(u, x + i, y, ' ', fg, bg, 0);
    int len = uw(s);
    if (len <= w) { put(u, x + (right ? w - len : 0), y, len, fg, bg, at, s); return; }
    int budget = w >= 4 ? w - 3 : w, n = put(u, x, y, budget, fg, bg, at, s);
    if (w >= 4) for (int i = 0; i < 3; i++) setc(u, x + n + i, y, '.', fg, bg, at);
}

static void box(UI *u, int x, int y, int w, int h, const char *title, uint32_t col) {
    for (int i = 1; i < w - 1; i++) { setc(u, x + i, y, 0x2500, col, C_BG, 0); setc(u, x + i, y + h - 1, 0x2500, col, C_BG, 0); }
    for (int j = 1; j < h - 1; j++) { setc(u, x, y + j, 0x2502, col, C_BG, 0); setc(u, x + w - 1, y + j, 0x2502, col, C_BG, 0); }
    setc(u, x, y, 0x256D, col, C_BG, 0); setc(u, x + w - 1, y, 0x256E, col, C_BG, 0);
    setc(u, x, y + h - 1, 0x2570, col, C_BG, 0); setc(u, x + w - 1, y + h - 1, 0x256F, col, C_BG, 0);
    if (title && *title) { char t[200]; snprintf(t, sizeof t, " %s ", title); put(u, x + 2, y, w - 4, col == C_BORDER ? C_DIM : col, C_BG, AT_BOLD, t); }
}

static void dur(char *out, int s) { if (s < 0) s = 0; snprintf(out, 16, "%d:%02d", (s / 60) % 1000, s % 60); }

/* ───────────── list rows ───────────── */

typedef struct { int title_x, title_w, artist_x, artist_w, album_x, album_w, time_x, plays_x; } Cols;
static Cols calc_cols(int x, int w) {
    Cols c; int album = w >= 84;
    int rest = w - 3 - (album ? 17 : 16);
    c.title_x = x + 3;
    c.title_w = album ? rest * 40 / 100 : rest * 58 / 100;
    c.artist_x = c.title_x + c.title_w + 1;
    c.artist_w = album ? rest * 30 / 100 : rest - c.title_w;
    c.album_x = c.artist_x + c.artist_w + 1;
    c.album_w = album ? rest - c.title_w - c.artist_w : 0;
    c.plays_x = x + w - 6;
    c.time_x = c.plays_x - 6;
    return c;
}

static void draw_track_row(UI *u, int x, int y, int w, TrackId id, int sel, int focused) {
    const Track *t = engine_track(u->e, id);
    if (!t) return;
    PlayerView pv; engine_player(u->e, &pv);
    int playing = pv.now == id;
    uint32_t bg = sel ? SEL_BG(focused) : C_BG;
    fill(u, x, y, w, 1, bg);
    Cols c = calc_cols(x, w);
    uint32_t fg = playing ? C_ACCENT : C_TEXT; int at = playing ? AT_BOLD : 0;
    if (playing) setc(u, x, y, 0x25B8, C_ACCENT, bg, AT_BOLD);
    if (engine_is_favorite(u->e, id)) setc(u, x + 1, y, 0x2665, C_PINK, bg, 0);
    if (engine_is_queued(u->e, id)) setc(u, x + 2, y, 0x2022, C_WARN, bg, 0);
    fit(u, c.title_x, y, c.title_w, fg, bg, at, t->title, 0);
    fit(u, c.artist_x, y, c.artist_w, playing ? C_ACCENT : C_DIM, bg, 0, t->artist, 0);
    if (c.album_w) fit(u, c.album_x, y, c.album_w, C_DIM, bg, 0, t->album, 0);
    char b[16]; if (t->duration_s) dur(b, t->duration_s); else snprintf(b, sizeof b, "--:--");
    fit(u, c.time_x, y, 5, C_DIM, bg, 0, b, 1);
    snprintf(b, sizeof b, "%d", t->plays); fit(u, c.plays_x, y, 6, C_DIM, bg, 0, b, 1);
}

static void draw_row(UI *u, const Row *r, int x, int y, int w, int sel, int focused) {
    uint32_t bg = sel ? SEL_BG(focused) : C_BG;
    char b[160];
    switch (r->kind) {
    case ROW_TRACK:
        if (u->tab == TAB_BROWSE) {                                 /* indented, numbered */
            const Track *t = engine_track(u->e, r->id); if (!t) return;
            PlayerView pv; engine_player(u->e, &pv); int playing = pv.now == r->id;
            fill(u, x, y, w, 1, bg);
            int ind = r->depth * 2;
            if (t->track_no) { snprintf(b, sizeof b, "%02d", t->track_no); put(u, x + ind, y, 2, C_DIM, bg, 0, b); }
            fit(u, x + ind + 4, y, w - ind - 12, playing ? C_ACCENT : C_TEXT, bg, playing ? AT_BOLD : 0, engine_is_real(u->e) ? r->label : t->title, 0);
            if (t->duration_s) dur(b, t->duration_s); else snprintf(b, sizeof b, "--:--"); fit(u, x + w - 6, y, 5, C_DIM, bg, 0, b, 1);
            if (playing) setc(u, x + ind - 2 > x ? x + ind - 2 : x, y, 0x25B8, C_ACCENT, bg, AT_BOLD);
        } else draw_track_row(u, x, y, w, r->id, sel, focused);
        break;
    case ROW_ARTIST: case ROW_ALBUM:
        fill(u, x, y, w, 1, bg);
        setc(u, x + r->depth * 2, y, r->expanded ? 0x25BE : 0x25B8, C_ACCENT, bg, 0);
        fit(u, x + r->depth * 2 + 2, y, w - r->depth * 2 - 13, r->kind == ROW_ARTIST ? C_TEXT : C_DIM, bg, r->kind == ROW_ARTIST ? AT_BOLD : 0, r->label, 0);
        snprintf(b, sizeof b, "%d tracks", r->count); fit(u, x + w - 11, y, 10, C_DIM, bg, 0, b, 1);
        break;
    case ROW_TEXT:
        fill(u, x, y, w, 1, C_BG);
        fit(u, x, y, w, r->depth ? C_ACCENT : C_TEXT, C_BG, r->depth ? AT_BOLD : 0, r->label, 0);
        break;
    }
}

static void clamp_cursor(int *c, int *t, int n, int h) {
    if (n <= 0) { *c = *t = 0; return; }
    if (*c < 0) *c = 0;
    if (*c >= n) *c = n - 1;
    if (*c < *t) *t = *c;
    if (*c >= *t + h) *t = *c - h + 1;
    if (*t > n - h) *t = n - h;
    if (*t < 0) *t = 0;
}

static void draw_left(UI *u, int x, int y, int w, int h) {
    const Row *rows; int n = engine_rows(u->e, u->tab, &rows);
    int total = engine_total_tracks(u->e);
    char title[200];
    switch (u->tab) {
    case TAB_LIBRARY: {
        const char *f = engine_filter(u->e);
        if (*f) snprintf(title, sizeof title, "Library - %d of %d match \"%s\"", n, total, f);
        else    snprintf(title, sizeof title, "Library - %d tracks", total);
        break; }
    case TAB_BROWSE:    snprintf(title, sizeof title, "Browse - artist > album > track  (tree, DFS)"); break;
    case TAB_FAVORITES: snprintf(title, sizeof title, "Playlist \"%s\" - %d tracks (doubly linked list)", engine_playlist_name(u->e), n); break;
    case TAB_TOP:       snprintf(title, sizeof title, "Top 25 by plays (heap)"); break;
    default:            snprintf(title, sizeof title, "X-ray"); break;
    }
    box(u, x, y, w, h, title, u->focus_q ? C_BORDER : C_ACCENT);
    int ix = x + 1, iw = w - 2, iy = y + 1, ih = h - 2;
    int hdr = u->tab == TAB_LIBRARY || u->tab == TAB_FAVORITES || u->tab == TAB_TOP;
    if (hdr) {
        Cols c = calc_cols(ix, iw);
        fill(u, ix, iy, iw, 1, C_BG);
        SortKey sk = engine_sort_key(u->e); char arrow[2] = { engine_sort_desc(u->e) ? 'v' : '^', 0 };
        struct { int x, w, key, right; const char *s; } hd[] = {
            { c.title_x, c.title_w, SORT_TITLE, 0, "Title" }, { c.artist_x, c.artist_w, SORT_ARTIST, 0, "Artist" },
            { c.album_x, c.album_w, SORT_ALBUM, 0, "Album" }, { c.time_x, 5, SORT_DURATION, 1, "Time" }, { c.plays_x, 6, SORT_PLAYS, 1, "Plays" } };
        for (int i = 0; i < 5; i++) {
            if (!hd[i].w) continue;
            char b[24]; int on = u->tab == TAB_LIBRARY && sk == (SortKey)hd[i].key;
            snprintf(b, sizeof b, "%s%s", hd[i].s, on ? arrow : "");
            fit(u, hd[i].x, iy, hd[i].w, on ? C_ACCENT : C_DIM, C_BG, on ? AT_BOLD : 0, b, hd[i].right);
        }
        iy++; ih--;
    }
    u->list_h = ih;
    clamp_cursor(&u->cur[u->tab], &u->top[u->tab], n, ih);
    for (int r = 0; r < ih; r++) fill(u, ix, iy + r, iw, 1, C_BG);
    if (!n) {
        const char *m = u->tab == TAB_FAVORITES ? "No favourites yet - press f on a track" : u->tab == TAB_LIBRARY ? "No matches" : "Nothing here";
        put(u, ix + 2, iy + 1, iw - 4, C_DIM, C_BG, 0, m);
    }
    for (int r = 0; r < ih && u->top[u->tab] + r < n; r++) {
        int i = u->top[u->tab] + r;
        draw_row(u, &rows[i], ix, iy + r, iw, i == u->cur[u->tab], !u->focus_q);
    }
    if (n > ih) {                                                   /* scrollbar thumb on the right border */
        int th = ih * ih / n; if (th < 1) th = 1;
        int ty = (ih - th) * u->top[u->tab] / (n - ih);
        for (int r = 0; r < th; r++) setc(u, x + w - 1, iy + ty + r, 0x2503, C_ACCENT, C_BG, 0);
    }
}

/* ───────────── right column ───────────── */

static void draw_now(UI *u, int x, int y, int w, int h) {
    PlayerView pv; engine_player(u->e, &pv);
    box(u, x, y, w, h, "Now playing", C_BORDER);
    int ix = x + 2, iw = w - 4, iy = y + 1;
    fill(u, x + 1, iy, w - 2, h - 2, C_BG);
    const Track *t = pv.now ? engine_track(u->e, pv.now) : NULL;
    char b[160], d1[16], d2[16];
    if (!t) {
        put(u, ix, iy, iw, C_DIM, C_BG, 0, "Nothing playing");
        put(u, ix, iy + 1, iw, C_DIM, C_BG, 0, "Press Enter on a track, or a to queue it");
    } else {
        fit(u, ix, iy, iw, C_ACCENT, C_BG, AT_BOLD, t->title, 0);
        snprintf(b, sizeof b, "%s - %s", t->artist, t->album); fit(u, ix, iy + 1, iw, C_TEXT, C_BG, 0, b, 0);
        if (engine_is_real(u->e)) {                                  /* real file: show where it lives */
            const char *sl = strrchr(t->path, '/'); char dir[400]; snprintf(dir, sizeof dir, "%.*s", (int)(sl - t->path), t->path);
            fit(u, ix, iy + 2, iw, C_DIM, C_BG, 0, dir, 0);
        } else {
            int bars = t->energy / 10;
            snprintf(b, sizeof b, "%s  %d bpm  energy ", GENRE_NAMES[t->genre], t->bpm);
            int n = put(u, ix, iy + 2, iw, C_DIM, C_BG, 0, b);
            for (int i = 0; i < 10; i++) setc(u, ix + n + i, iy + 2, i < bars ? 0x2588 : 0x2591, i < bars ? C_PINK : C_BORDER, C_BG, 0);
        }
        dur(d1, pv.position_ms / 1000); dur(d2, pv.duration_ms / 1000);
        int pw = iw - 12; if (pw < 4) pw = 4;
        put(u, ix, iy + 3, 5, C_TEXT, C_BG, 0, d1);
        int fillw = pv.duration_ms ? (int)((long long)pw * pv.position_ms / pv.duration_ms) : 0;
        for (int i = 0; i < pw; i++) setc(u, ix + 6 + i, iy + 3, i == fillw ? 0x25CF : i < fillw ? 0x2501 : 0x2500, i <= fillw ? C_ACCENT : C_BORDER, C_BG, 0);
        fit(u, ix + 7 + pw, iy + 3, 5, C_TEXT, C_BG, 0, d2, 1);
    }
    /* the ring buffer, drawn the way it really is: filled arc from head, wrapping past the end */
    int bw = iw - 22; if (bw > 64) bw = 64; if (bw < 8) bw = 8;
    put(u, ix, iy + 4, 7, C_DIM, C_BG, 0, "buffer ");
    for (int i = 0; i < bw; i++) {
        int s = i * pv.buf_cap / bw, off = (s - pv.buf_head + pv.buf_cap) % pv.buf_cap;
        int on = off < pv.buf_len;
        setc(u, ix + 7 + i, iy + 4, on ? 0x2588 : 0x2591, on ? (pv.buf_len * 4 < pv.buf_cap ? C_WARN : C_ACCENT) : C_BORDER, C_BG, 0);
    }
    snprintf(b, sizeof b, " %d/%d", pv.buf_len, pv.buf_cap); put(u, ix + 7 + bw, iy + 4, iw - 7 - bw, C_DIM, C_BG, 0, b);
    snprintf(b, sizeof b, "ring: head %d tail %d  underruns %d%s", pv.buf_head, pv.buf_tail, pv.underruns, pv.bad_net ? " BAD NET" : "");
    fit(u, ix, iy + 5, iw, pv.bad_net ? C_WARN : C_DIM, C_BG, 0, b, 0);
    const char *st = !t ? "stopped" : pv.buffering ? "buffering..." : pv.playing ? "playing" : "paused";
    uint32_t sc = !t ? C_DIM : pv.buffering ? C_WARN : pv.playing ? C_ACCENT : C_DIM;
    setc(u, ix, iy + 6, 0x25CF, sc, C_BG, 0);
    if (engine_is_real(u->e)) snprintf(b, sizeof b, " %s   volume %d%%", st, engine_volume(u->e));
    else snprintf(b, sizeof b, " %s   speed x%d", st, SPEEDS[u->speed]);
    put(u, ix + 1, iy + 6, iw - 1, C_TEXT, C_BG, 0, b);
}

static void draw_history(UI *u, int x, int y, int w, int h) {
    char t[64]; int n = engine_history_len(u->e);
    snprintf(t, sizeof t, "History - stack, %d", n);
    box(u, x, y, w, h, t, C_BORDER);
    fill(u, x + 1, y + 1, w - 2, h - 2, C_BG);
    if (!n) put(u, x + 2, y + 1, w - 4, C_DIM, C_BG, 0, "Empty");
    for (int k = 0; k < h - 2 && k < n; k++) {
        const Track *tr = engine_track(u->e, engine_history_at(u->e, k)); char b[120];
        snprintf(b, sizeof b, "%s - %s", tr->title, tr->artist);
        fit(u, x + 2, y + 1 + k, w - 4, k == 0 ? C_TEXT : C_DIM, C_BG, 0, b, 0);
    }
}

static void draw_queue(UI *u, int x, int y, int w, int h) {
    int n = engine_queue_len(u->e), total = 0;
    for (int i = 0; i < n; i++) total += engine_track(u->e, engine_queue_at(u->e, i))->duration_s;
    char t[96]; snprintf(t, sizeof t, "Up next - deque, %d tracks, %d:%02d:%02d", n, total / 3600, total / 60 % 60, total % 60);
    box(u, x, y, w, h, t, u->focus_q ? C_ACCENT : C_BORDER);
    fill(u, x + 1, y + 1, w - 2, h - 2, C_BG);
    int ih = h - 2; u->queue_h = ih;
    clamp_cursor(&u->qcur, &u->qtop, n, ih);
    if (!n) { put(u, x + 2, y + 1, w - 4, C_DIM, C_BG, 0, "Empty - a add, n next, r radio"); return; }
    for (int r = 0; r < ih && u->qtop + r < n; r++) {
        int i = u->qtop + r, sel = u->focus_q && i == u->qcur;
        uint32_t bg = sel ? C_SEL : C_BG;
        const Track *tr = engine_track(u->e, engine_queue_at(u->e, i)); char b[160], d[16];
        fill(u, x + 1, y + 1 + r, w - 2, 1, bg);
        snprintf(b, sizeof b, "%2d", i + 1); put(u, x + 2, y + 1 + r, 2, C_DIM, bg, 0, b);
        snprintf(b, sizeof b, "%s - %s", tr->title, tr->artist);
        fit(u, x + 5, y + 1 + r, w - 13, C_TEXT, bg, 0, b, 0);
        dur(d, tr->duration_s); fit(u, x + w - 7, y + 1 + r, 5, C_DIM, bg, 0, d, 1);
    }
}

/* ───────────── frame ───────────── */

static const char *HELP_L[] = {
    "NAVIGATE", "up down j k   move", "PgUp PgDn    page", "1-5          tabs", "tab          list <-> queue", "left right    collapse / expand",
    "enter        play / open", "/            search: words, or", "             2:30-4:00  >3:00  <2:00", "o  O         sort key / direction", ":  commands   :play :vol :seek :pl", "q  quit    ?  help    t  theme" };
static const char *HELP_R[] = {
    "PLAYBACK", "space        pause", ".  ,         next / previous", "+  -         volume (demo: speed)", "b            bad network", "[  ]         seek -10 s / +10 s",
    "QUEUE", "a  add    n  play next", "x  remove (queue, favourites)", "J  K         move item down / up", "s shuffle  c clear  u undo", "f  favourite   g  journey   r  radio" };

static void draw_help(UI *u) {
    int w = 76, h = 16, x = (u->cols - w) / 2, y = (u->rows - h) / 2;
    fill(u, x, y, w, h, C_BG);
    box(u, x, y, w, h, "Keys", C_ACCENT);
    for (int i = 0; i < 12; i++) {
        put(u, x + 3, y + 2 + i, 36, HELP_L[i][0] >= 'A' && HELP_L[i][0] <= 'Z' && !strchr(HELP_L[i], ' ') ? C_ACCENT : C_TEXT, C_BG, 0, HELP_L[i]);
        put(u, x + 40, y + 2 + i, 34, HELP_R[i][0] >= 'A' && HELP_R[i][0] <= 'Z' && !strchr(HELP_R[i], ' ') ? C_ACCENT : C_TEXT, C_BG, 0, HELP_R[i]);
    }
    put(u, x + 3, y + h - 2, w - 6, C_DIM, C_BG, 0, "press any key");
}

void ui_render(UI *u) {
    for (int i = 0; i < u->cols * u->rows; i++) u->grid[i] = (Cell){ ' ', C_TEXT, C_BG, 0 };
    if (u->cols < 80 || u->rows < 24) { put(u, 1, 1, u->cols - 2, C_WARN, C_BG, 0, "Terminal too small: need at least 80x24"); return; }
    unsigned seq; const char *m = engine_message(u->e, &seq);
    if (seq != u->seq) { u->seq = seq; u->msg_age = 0; snprintf(u->msg, sizeof u->msg, "%s", m); }

    fill(u, 0, 0, u->cols, 1, C_BAR);
    put(u, 1, 0, 8, C_ACCENT, C_BAR, AT_BOLD, "\xE2\x99\xAA NAVA");
    int x = 11;
    for (int t = 0; t < TAB_COUNT; t++) {
        char b[32]; snprintf(b, sizeof b, " %d %s ", t + 1, TAB_NAMES[t]);
        x += put(u, x, 0, 20, t == u->tab ? C_DARK : C_DIM, t == u->tab ? C_ACCENT : C_BAR, t == u->tab ? AT_BOLD : 0, b) + 1;
    }
    PlayerView pv; engine_player(u->e, &pv);
    char r[64];
    if (engine_is_real(u->e)) { int pr = engine_scan_progress(u->e); if (pr < 100) snprintf(r, sizeof r, "reading lengths %d%% ", pr); else if (audio_is_silent()) snprintf(r, sizeof r, "NO SOUND DEVICE (silent)  vol %d%% ", engine_volume(u->e)); else snprintf(r, sizeof r, "vol %d%% ", engine_volume(u->e)); }
    else snprintf(r, sizeof r, "speed x%d ", SPEEDS[u->speed]);
    put(u, u->cols - (int)strlen(r) - 1, 0, 40, (u->speed || (engine_is_real(u->e) && audio_is_silent())) ? C_WARN : C_DIM, C_BAR, 0, r);

    int H = u->rows - 3, LW = u->cols * 58 / 100, RW = u->cols - LW;
    draw_left(u, 0, 1, LW, H);
    int nowh = 9, histh = 6, qh = H - nowh - histh;
    draw_now(u, LW, 1, RW, nowh);
    draw_queue(u, LW, 1 + nowh, RW, qh);
    draw_history(u, LW, 1 + nowh + qh, RW, histh);

    int sy = u->rows - 2;
    fill(u, 0, sy, u->cols, 1, C_BG); fill(u, 0, sy + 1, u->cols, 1, C_BAR);
    if (u->searching) {
        put(u, 1, sy, 3, C_ACCENT, C_BG, AT_BOLD, u->cmd ? ": " : "/ ");
        int k = put(u, 3, sy, u->cols - 40, C_TEXT, C_BG, 0, u->search);
        setc(u, 3 + k, sy, 0x2588, C_ACCENT, C_BG, 0);
        if (u->cmd) put(u, 5 + k, sy, 60, C_DIM, C_BG, 0, "  play WORDS | vol N | seek M:SS | pl new/use/del/queue/list");
        else {
            const Row *rr; int cnt = engine_rows(u->e, TAB_LIBRARY, &rr); char b[64];
            snprintf(b, sizeof b, "%d / %d", cnt, engine_total_tracks(u->e));
            put(u, u->cols - 16, sy, 15, C_DIM, C_BG, 0, b);
            put(u, 5 + k, sy, 40, C_DIM, C_BG, 0, "  words, or 2:30-4:00 / >3:00 / <2:00");
        }
    } else if (u->confirm) {
        put(u, 1, sy, u->cols - 2, C_WARN, C_BG, AT_BOLD, engine_is_real(u->e)
            ? "Quit Nava?   y / Enter = save session and quit    d = quit and forget the session    any other key = stay"
            : "Quit Nava?   y / Enter = quit    any other key = stay");
    } else if (u->msg[0] && u->msg_age < 4000) put(u, 1, sy, u->cols - 2, C_WARN, C_BG, 0, u->msg);
    const char *hint = u->searching ? " enter keep   esc clear" : u->focus_q ? " up/down move   J/K reorder   x remove   enter play   tab back" :
        " enter play  a queue  n next  f fav  g journey  r radio  s shuffle  u undo  / search  ? help  q quit";
    put(u, 0, sy + 1, u->cols, C_DIM, C_BAR, 0, hint);
    if (u->help) draw_help(u);
}

/* ───────────── input ───────────── */

static const Row *cur_row(UI *u) {
    const Row *rows; int n = engine_rows(u->e, u->tab, &rows);
    int *c = &u->cur[u->tab];
    if (n <= 0) return NULL;
    if (*c >= n) *c = n - 1;
    if (*c < 0) *c = 0;
    return &rows[*c];
}
static int row_count(UI *u) { const Row *r; return engine_rows(u->e, u->tab, &r); }

static void move(UI *u, int d) {
    if (u->focus_q) { u->qcur += d; int n = engine_queue_len(u->e); if (u->qcur >= n) u->qcur = n - 1; if (u->qcur < 0) u->qcur = 0; return; }
    int n = row_count(u); int *c = &u->cur[u->tab];
    *c += d; if (*c >= n) *c = n - 1; if (*c < 0) *c = 0;
}

static void theme_file(char *out, size_t n) { const char *h = getenv("HOME"); snprintf(out, n, "%s/.config/nava/theme", h ? h : "."); }
static void set_theme(UI *u, int i, int announce) {
    T = &THEMES[((i % NTHEMES) + NTHEMES) % NTHEMES];
    if (announce) { char b[64]; snprintf(b, sizeof b, "Theme: %s  (t = next, :theme NAME)", T->name); engine_notify(u->e, b); }
    if (announce && engine_is_real(u->e)) {                         /* remember the choice (real mode only: the demo never writes files) */
        char f[600], d[600]; theme_file(f, sizeof f); snprintf(d, sizeof d, "%s", f);
        char *sl = strrchr(d, '/');
        if (sl) { *sl = 0; for (char *p = d + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(d, 0755); *p = '/'; } mkdir(d, 0755); }
        FILE *o = fopen(f, "w"); if (o) { fprintf(o, "%s\n", T->name); fclose(o); }
    }
}
static int theme_index(void) { return (int)(T - THEMES); }

static void run_command(UI *u, char *c) {
    Engine *e = u->e;
    while (*c == ' ') c++;
    char *arg = strchr(c, ' ');
    if (arg) { *arg++ = 0; while (*arg == ' ') arg++; } else arg = c + strlen(c);
    if (!strcmp(c, "vol")) engine_set_volume(e, atoi(arg));
    else if (!strcmp(c, "seek")) { int m = 0, sec = 0; if (sscanf(arg, "%d:%d", &m, &sec) == 2) engine_seek(e, (m * 60 + sec) * 1000); else engine_seek(e, atoi(arg) * 1000); }
    else if (!strcmp(c, "play")) {
        u->tab = TAB_LIBRARY; u->cur[TAB_LIBRARY] = u->top[TAB_LIBRARY] = 0;
        snprintf(u->search, sizeof u->search, "%s", arg);
        const Row *rows;
        if (engine_set_filter(e, arg) > 0 && engine_rows(e, TAB_LIBRARY, &rows) > 0) engine_play_now(e, rows[0].id);
        else engine_notify(e, "Nothing matches that");
    } else if (!strcmp(c, "pl")) {
        char *rest = strchr(arg, ' ');
        if (rest) { *rest++ = 0; while (*rest == ' ') rest++; } else rest = arg + strlen(arg);
        if (!strcmp(arg, "new")) { engine_playlist_new(e, rest); }
        else if (!strcmp(arg, "use") || !strcmp(arg, "show")) { if (engine_playlist_select(e, rest)) u->tab = TAB_FAVORITES; }
        else if (!strcmp(arg, "del")) engine_playlist_delete(e, rest);
        else if (!strcmp(arg, "queue")) engine_playlist_enqueue(e);
        else if (!strcmp(arg, "list")) {
            char b[112] = "Playlists: "; 
            for (int i = 0; i < engine_playlist_count(e); i++) {
                const char *nm = engine_playlist_name_at(e, i);
                size_t l = strlen(b);
                snprintf(b + l, sizeof b - l, "%s%s%s", i ? ", " : "", nm, !strcmp(nm, engine_playlist_name(e)) ? "*" : "");
            }
            engine_notify(e, b);
        } else engine_notify(e, ":pl new NAME | use NAME | del NAME | queue | list");
    } else if (!strcmp(c, "theme")) {
        int found = -1;
        for (int i = 0; i < NTHEMES; i++) if (!strcasecmp(arg, THEMES[i].name)) found = i;
        if (found >= 0) set_theme(u, found, 1);
        else { char b[112] = "Themes:"; for (int i = 0; i < NTHEMES; i++) { size_t l = strlen(b); snprintf(b + l, sizeof b - l, " %s", THEMES[i].name); } engine_notify(u->e, b); }
    } else if (!strcmp(c, "q") || !strcmp(c, "quit")) { if (engine_is_real(e)) engine_session_save(e); u->quit = 1; }
    else if (*c) engine_notify(e, "Commands: play WORDS | vol N | seek M:SS | pl new/use/del/queue/list");
}

static void search_key(UI *u, int k) {
    if (u->cmd) {                                                  /* the ":" command line: just edit the text */
        size_t n = strlen(u->search);
        if (k == K_ENTER) { u->searching = u->cmd = 0; char c[64]; snprintf(c, sizeof c, "%s", u->search); u->search[0] = 0; run_command(u, c); if (u->tab == TAB_LIBRARY) snprintf(u->search, sizeof u->search, "%s", engine_filter(u->e)); }
        else if (k == K_ESC) { u->searching = u->cmd = 0; u->search[0] = 0; }
        else if (k == K_BACKSPACE) { if (n) u->search[n - 1] = 0; else u->searching = u->cmd = 0; }
        else if (k >= 32 && k < 127 && n < sizeof u->search - 1) { u->search[n] = (char)k; u->search[n + 1] = 0; }
        return;
    }
    size_t n = strlen(u->search);
    if (k == K_ENTER) u->searching = 0;
    else if (k == K_ESC) { u->searching = 0; u->search[0] = 0; engine_set_filter(u->e, ""); }
    else if (k == K_BACKSPACE) { if (n) u->search[n - 1] = 0; }
    else if (k >= 32 && k < 127 && n < sizeof u->search - 1) { u->search[n] = (char)k; u->search[n + 1] = 0; }
    engine_set_filter(u->e, u->search);
    u->cur[TAB_LIBRARY] = u->top[TAB_LIBRARY] = 0;
}

void ui_key(UI *u, int k) {
    Engine *e = u->e;
    if (u->help) { u->help = 0; return; }
    if (u->confirm) {                                              /* quit confirmation: any key answers it */
        u->confirm = 0;
        if (k == 'y' || k == 'Y' || k == 'q' || k == K_ENTER) { if (engine_is_real(e)) engine_session_save(e); u->quit = 1; }
        else if ((k == 'd' || k == 'D') && engine_is_real(e)) { engine_session_clear(e); u->quit = 1; }
        return;
    }
    if (u->searching) { search_key(u, k); return; }
    const Row *r = u->focus_q ? NULL : cur_row(u);
    switch (k) {
    case 'q': u->confirm = 1; return;                               /* never quit by accident: ask first */
    case '?': u->help = 1; return;
    case '1': case '2': case '3': case '4': case '5': u->tab = k - '1'; u->focus_q = 0; return;
    case K_TAB: u->focus_q = !u->focus_q && engine_queue_len(e) > 0; return;
    case K_UP: case 'k': move(u, -1); return;
    case K_DOWN: case 'j': move(u, 1); return;
    case K_PGUP: move(u, -(u->focus_q ? u->queue_h : u->list_h)); return;
    case K_PGDN: move(u, u->focus_q ? u->queue_h : u->list_h); return;
    case K_HOME: move(u, -1000000); return;
    case K_END: move(u, 1000000); return;
    case ' ': engine_toggle_pause(e); return;
    case '.': case '>': engine_next(e); return;
    case ',': case '<': engine_prev(e); return;
    case '+': case '=': if (engine_is_real(e)) engine_set_volume(e, engine_volume(e) + 5); else if (u->speed < NSPEEDS - 1) u->speed++; return;
    case '-': if (engine_is_real(e)) engine_set_volume(e, engine_volume(e) - 5); else if (u->speed > 0) u->speed--; return;
    case 'b': engine_toggle_bad_net(e); return;
    case 's': engine_queue_shuffle(e); return;
    case 'c': engine_queue_clear(e); u->focus_q = 0; return;
    case 'u': engine_undo(e); return;
    case '/': u->tab = TAB_LIBRARY; u->focus_q = 0; u->searching = 1; return;
    case 't': set_theme(u, theme_index() + 1, 1); return;
    case ':': u->searching = u->cmd = 1; u->search[0] = 0; return;
    case '[': engine_seek_rel(e, -10000); return;
    case ']': engine_seek_rel(e, 10000); return;
    case K_ESC: if (*engine_filter(e)) { u->search[0] = 0; engine_set_filter(e, ""); } return;
    case 'o': case 'O': {
        SortKey sk = engine_sort_key(e); int d = engine_sort_desc(e);
        if (k == 'O') d = !d; else { sk = (SortKey)((sk + 1) % SORT_COUNT); d = sk == SORT_PLAYS; }
        engine_set_sort(e, sk, d); u->tab = TAB_LIBRARY; return; }
    }
    if (u->focus_q) {                                              /* keys that act on the queue */
        int n = engine_queue_len(e);
        if (!n) { u->focus_q = 0; return; }
        if (k == K_ENTER) { engine_queue_play(e, u->qcur); if (!engine_queue_len(e)) u->focus_q = 0; }
        else if (k == 'x' || k == K_DELETE) { engine_queue_remove(e, u->qcur); if (!engine_queue_len(e)) u->focus_q = 0; }
        else if (k == 'J') u->qcur = engine_queue_move(e, u->qcur, 1);
        else if (k == 'K') u->qcur = engine_queue_move(e, u->qcur, -1);
        return;
    }
    if (!r) return;
    int node = r->kind == ROW_ARTIST || r->kind == ROW_ALBUM;
    switch (k) {
    case K_ENTER: if (node) engine_expand(e, r, !r->expanded); else engine_play_now(e, r->id); break;
    case K_RIGHT: case 'l': if (node) engine_expand(e, r, 1); break;
    case K_LEFT:  case 'h': if (node) engine_expand(e, r, 0); break;
    case 'a': if (node) engine_enqueue_node(e, r); else if (r->kind == ROW_TRACK) engine_enqueue(e, r->id); break;
    case 'n': if (r->kind == ROW_TRACK) engine_play_next(e, r->id); break;
    case 'f': if (r->kind == ROW_TRACK) engine_toggle_favorite(e, r->id); break;
    case 'g': if (r->kind == ROW_TRACK) engine_journey_to(e, r->id); break;
    case 'r': engine_radio(e); break;
    case 'x': if (u->tab == TAB_FAVORITES && r->kind == ROW_TRACK) engine_toggle_favorite(e, r->id); break;
    case 'J': case 'K': if (u->tab == TAB_FAVORITES && engine_favorite_move(e, r->id, k == 'J' ? 1 : -1)) move(u, k == 'J' ? 1 : -1); break;
    }
}

void ui_tick(UI *u, int dt) { engine_tick(u->e, dt * SPEEDS[u->speed]); u->msg_age += dt; }
int  ui_wants_quit(const UI *u) { return u->quit; }

/* ───────────── output ───────────── */

static size_t enc(uint32_t c, char *o) {
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
    o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63)); return 4;
}

void ui_flush(UI *u, int fd) {
    size_t cap = (size_t)u->cols * u->rows * 64 + 64, len = 0;
    char *o = malloc(cap);
    if (!o) return;
    len += (size_t)snprintf(o + len, cap - len, "\x1b[?2026h");
    for (int y = 0; y < u->rows; y++) {
        Cell *row = &u->grid[y * u->cols], *old = &u->prev[y * u->cols];
        if (!u->full && !memcmp(row, old, sizeof(Cell) * (size_t)u->cols)) continue;     /* unchanged line: skip */
        len += (size_t)snprintf(o + len, cap - len, "\x1b[%d;1H", y + 1);
        uint32_t fg = 0xFFFFFFFF, bg = 0xFFFFFFFF; int at = -1;
        for (int x = 0; x < u->cols; x++) {
            Cell *c = &row[x];
            if (!c->ch) continue;                                    /* second half of a wide character */
            if (c->at != at) { len += (size_t)snprintf(o + len, cap - len, c->at ? "\x1b[0;1m" : "\x1b[0m"); at = c->at; fg = bg = 0xFFFFFFFF; }
            if (c->fg != fg) { len += (size_t)snprintf(o + len, cap - len, "\x1b[38;2;%u;%u;%um", c->fg >> 16, c->fg >> 8 & 255, c->fg & 255); fg = c->fg; }
            if (c->bg != bg) { len += (size_t)snprintf(o + len, cap - len, "\x1b[48;2;%u;%u;%um", c->bg >> 16, c->bg >> 8 & 255, c->bg & 255); bg = c->bg; }
            len += enc(c->ch, o + len);
            if (c->ch >= 0x80) {                                     /* terminals disagree about the width of some symbols: re-sync the column */
                int w = (x + 1 < u->cols && !row[x + 1].ch) ? 2 : 1;
                len += (size_t)snprintf(o + len, cap - len, "\x1b[%dG", x + w + 1);
            }
        }
    }
    len += (size_t)snprintf(o + len, cap - len, "\x1b[0m\x1b[?2026l");
    memcpy(u->prev, u->grid, sizeof(Cell) * (size_t)u->cols * (size_t)u->rows);
    u->full = 0;
    for (size_t off = 0; off < len;) { ssize_t n = write(fd, o + off, len - off); if (n <= 0) break; off += (size_t)n; }
    free(o);
}

void ui_dump_text(const UI *u, FILE *out) {
    for (int y = 0; y < u->rows; y++) {
        char line[4096]; size_t n = 0;
        for (int x = 0; x < u->cols; x++) if (u->grid[y * u->cols + x].ch) n += enc(u->grid[y * u->cols + x].ch, line + n);
        while (n && line[n - 1] == ' ') n--;
        fwrite(line, 1, n, out); fputc('\n', out);
    }
}

/* ───────────── life cycle ───────────── */

void ui_resize(UI *u, int cols, int rows) {
    if (cols == u->cols && rows == u->rows && u->grid) return;
    free(u->grid); free(u->prev);
    u->cols = cols; u->rows = rows;
    u->grid = calloc((size_t)cols * rows, sizeof(Cell)); u->prev = calloc((size_t)cols * rows, sizeof(Cell));
    u->full = 1;
}
UI *ui_create(Engine *e, int cols, int rows) {
    UI *u = calloc(1, sizeof *u);
    u->e = e; u->list_h = 10; u->queue_h = 8; u->msg_age = 99999;   /* seq 0: a message made before the UI existed ("session restored") is shown */
    ui_resize(u, cols, rows);
    T = &THEMES[0];
    if (engine_is_real(e)) {                                         /* restore the saved theme */
        char f[600], nm[32] = ""; theme_file(f, sizeof f);
        FILE *in = fopen(f, "r");
        if (in) { if (fgets(nm, sizeof nm, in)) nm[strcspn(nm, "\r\n")] = 0; fclose(in); }
        for (int i = 0; i < NTHEMES; i++) if (!strcasecmp(nm, THEMES[i].name)) T = &THEMES[i];
    }
    return u;
}
void ui_destroy(UI *u) { if (u) { free(u->grid); free(u->prev); free(u); } }
