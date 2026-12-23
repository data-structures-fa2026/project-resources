/* scan.c — GIVEN: finding music files, reading tags. Nothing here is about data structures. */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "scan.h"

static uint32_t fnv(const char *s) { uint32_t h = 2166136261u; for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u; return h; }

static int is_audio(const char *n) {
    const char *dot = strrchr(n, '.');
    return dot && (!strcasecmp(dot, ".mp3") || !strcasecmp(dot, ".flac") || !strcasecmp(dot, ".wav"));
}


typedef struct { Track *a; int n, cap; } Found;

/* Recursive depth-first walk of the real file system. */
static void scan_dir(Found *out, const char *dir, int depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) && out->n < 200000) {
        if (de->d_name[0] == '.') continue;
        char p[400]; struct stat st;
        if (snprintf(p, sizeof p, "%s/%s", dir, de->d_name) >= (int)sizeof p || lstat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth < 12) scan_dir(out, p, depth + 1); }
        else if (S_ISREG(st.st_mode) && is_audio(de->d_name)) {
            if (out->n == out->cap) { int nc = out->cap ? out->cap * 2 : 256; Track *t = realloc(out->a, (size_t)nc * sizeof *t); if (!t) break; out->a = t; out->cap = nc; }
            Track *t = &out->a[out->n++]; memset(t, 0, sizeof *t); snprintf(t->path, sizeof t->path, "%s", p);
        }
    }
    closedir(d);
}
static int cmp_path(const void *a, const void *b) { return strcmp(((const Track *)a)->path, ((const Track *)b)->path); }
static int cmp_id(const void *a, const void *b) { uint32_t x = (*(Track *const *)a)->id, y = (*(Track *const *)b)->id; return (x > y) - (x < y); }

/* Tags from the folder layout: Artist/Album/05 - Title.mp3  (ID3 tags, if present, override this). */
static void guess_tags(Track *t, const char *root) {
    char buf[400], stem[200]; char *parts[16]; int n = 0;
    snprintf(buf, sizeof buf, "%s", t->path + strlen(root) + 1);
    for (char *p = strtok(buf, "/"); p && n < 16; p = strtok(NULL, "/")) parts[n++] = p;
    snprintf(stem, sizeof stem, "%s", parts[n - 1]);
    char *dot = strrchr(stem, '.'); if (dot) *dot = 0;
    char *s = stem; int no = 0;
    while (isdigit((unsigned char)*s)) no = no * 10 + (*s++ - '0');
    if (s != stem) while (*s == ' ' || *s == '-' || *s == '.' || *s == '_') s++;
    const char *artist = "Unknown Artist", *album = "Unknown Album";
    if (n >= 3) { artist = parts[n - 3]; album = parts[n - 2]; }
    else if (n == 2) artist = album = parts[0];
    char *sep = n < 3 ? strstr(s, " - ") : NULL;
    char art2[40];
    if (sep) { snprintf(art2, sizeof art2, "%.*s", (int)(sep - s), s); artist = art2; s = sep + 3; }
    t->track_no = no;
    snprintf(t->title, sizeof t->title, "%s", *s ? s : stem);
    snprintf(t->artist, sizeof t->artist, "%s", artist);
    snprintf(t->album, sizeof t->album, "%s", album);
}

static void utf8_put(char *out, size_t cap, size_t *n, unsigned c) {
    char b[4]; size_t k = 0;
    if (c < 0x80) b[k++] = (char)c;
    else if (c < 0x800) { b[k++] = (char)(0xC0 | c >> 6); b[k++] = (char)(0x80 | (c & 63)); }
    else { b[k++] = (char)(0xE0 | c >> 12); b[k++] = (char)(0x80 | (c >> 6 & 63)); b[k++] = (char)(0x80 | (c & 63)); }
    if (*n + k < cap) { memcpy(out + *n, b, k); *n += k; }
}
static void id3_text(int enc, const unsigned char *d, size_t len, char *out, size_t cap) {
    size_t n = 0, i = 0; int be = enc == 2;
    if (enc == 1 && len >= 2) { if (d[0] == 0xFE && d[1] == 0xFF) { be = 1; i = 2; } else if (d[0] == 0xFF && d[1] == 0xFE) i = 2; }
    if (enc == 1 || enc == 2) for (; i + 1 < len; i += 2) { unsigned c = be ? d[i] << 8 | d[i + 1] : d[i + 1] << 8 | d[i]; if (!c) break; utf8_put(out, cap, &n, c); }
    else for (; i < len && d[i]; i++) { if (enc == 0) utf8_put(out, cap, &n, d[i]); else if (n + 1 < cap) out[n++] = (char)d[i]; }
    out[n] = 0;
}
static void read_id3(Track *t) {                                    /* ID3v2.3 / 2.4: title, artist, album, track number */
    FILE *f = fopen(t->path, "rb");
    if (!f) return;
    unsigned char h[10];
    if (fread(h, 1, 10, f) != 10 || memcmp(h, "ID3", 3) || (h[3] != 3 && h[3] != 4)) { fclose(f); return; }
    size_t size = (size_t)h[6] << 21 | (size_t)h[7] << 14 | (size_t)h[8] << 7 | h[9];
    if (size > (1u << 20)) size = 1u << 20;
    unsigned char *b = malloc(size + 1);
    if (b && fread(b, 1, size, f) == size) {
        for (size_t p = 0; p + 11 <= size;) {
            const unsigned char *fr = b + p;
            if (!fr[0]) break;
            size_t fs = h[3] == 4 ? (size_t)fr[4] << 21 | (size_t)fr[5] << 14 | (size_t)fr[6] << 7 | fr[7]
                                  : (size_t)fr[4] << 24 | (size_t)fr[5] << 16 | (size_t)fr[6] << 8 | fr[7];
            if (fs < 2 || p + 10 + fs > size) break;
            char tmp[128]; tmp[0] = 0;
            if (!memcmp(fr, "TIT2", 4) || !memcmp(fr, "TPE1", 4) || !memcmp(fr, "TALB", 4) || !memcmp(fr, "TRCK", 4)) {
                id3_text(fr[10], fr + 11, fs - 1, tmp, sizeof tmp);
                if (tmp[0]) {
                    if (!memcmp(fr, "TIT2", 4)) snprintf(t->title, sizeof t->title, "%s", tmp);
                    else if (!memcmp(fr, "TPE1", 4)) snprintf(t->artist, sizeof t->artist, "%s", tmp);
                    else if (!memcmp(fr, "TALB", 4)) snprintf(t->album, sizeof t->album, "%s", tmp);
                    else t->track_no = atoi(tmp);
                }
            }
            p += 10 + fs;
        }
    }
    free(b); fclose(f);
}

Track *scan_library(const char *root, int *n, char *rootdir_out, char *err, size_t errsz) {
    char rp[PATH_MAX]; struct stat st;
    if (!realpath(root, rp)) { snprintf(err, errsz, "%s: %s", root, strerror(errno)); return NULL; }
    if (stat(rp, &st) || !S_ISDIR(st.st_mode)) { snprintf(err, errsz, "%s is not a folder", rp); return NULL; }
    Found f = { NULL, 0, 0 };
    scan_dir(&f, rp, 0);
    if (!f.n) { snprintf(err, errsz, "no .mp3 / .flac / .wav files under %s", rp); free(f.a); return NULL; }
    qsort(f.a, (size_t)f.n, sizeof *f.a, cmp_path);
    for (int i = 0; i < f.n; i++) { f.a[i].id = fnv(f.a[i].path); guess_tags(&f.a[i], rp); read_id3(&f.a[i]); }
    Track **p = malloc((size_t)f.n * sizeof *p);                      /* make ids unique: sort by id, bump duplicates, repeat */
    if (p) { for (int i = 0; i < f.n; i++) p[i] = &f.a[i];
        for (int dup = 1; dup;) { dup = 0; qsort(p, (size_t)f.n, sizeof *p, cmp_id);
            for (int i = 0; i < f.n; i++) if (!p[i]->id || (i && p[i]->id == p[i - 1]->id)) { p[i]->id++; dup = 1; } }
        free(p); }
    snprintf(rootdir_out, 400, "%s", rp);
    *n = f.n;
    return f.a;
}
