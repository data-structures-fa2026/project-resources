/* engine.c — YOURS. This is the brain of Nava.
 *
 * Right now every function is a stub that says "not implemented yet", so the program runs and shows an empty player.
 * Replace the stubs one feature at a time. Each one you finish lights up a part of the screen.
 *
 * Suggested order (see the project document for what each feature needs from a data structure):
 *   1. Keep the tracks in a structure of yours, and make engine_rows(TAB_LIBRARY) return them  -> the Library fills up
 *   2. engine_set_sort                                                                          -> columns sort
 *   3. engine_play_now / next / prev / pause + the queue + history                              -> music plays
 *   4. undo, playlists, search, top 25, browse tree, journey / radio, session save & restore
 *
 * You decide which data structure serves which feature. Write down WHY in DECISIONS.md.
 * Given helpers: scan_library() (finds the files), audio_load / audio_pump / audio_status (real sound, see audio.h),
 * dataset_generate() (fake catalogue for --demo), rng_*() (random numbers). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "engine.h"
#include "scan.h"
/* #include "ds.h"   <- once you have written your structures */

struct Engine {
    int real, volume;
    Track *tracks; int ntracks;        /* TODO: put these into YOUR data structures, then free the array */
    char rootdir[400];
    char msg[112]; unsigned seq;
};

static void say(Engine *e, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vsnprintf(e->msg, sizeof e->msg, fmt, ap); va_end(ap); e->seq++;
}
static void todo(Engine *e, const char *what) { say(e, "Not implemented yet: %s", what); }

/* ── life cycle ── */
Engine *engine_create(uint32_t seed, int ntracks) {                 /* --demo: fake catalogue, simulated audio (optional for you) */
    Engine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->tracks = dataset_generate(seed, ntracks, &e->ntracks);
    e->volume = 80;
    todo(e, "everything. Start with engine_rows(TAB_LIBRARY)");
    return e;
}
Engine *engine_create_real(const char *root, char *err, size_t errsz) {
    Engine *e = calloc(1, sizeof *e);
    if (!e) return NULL;
    e->real = 1; e->volume = 80;
    e->tracks = scan_library(root, &e->ntracks, e->rootdir, err, errsz);
    if (!e->tracks) { free(e); return NULL; }
    todo(e, "everything. Start with engine_rows(TAB_LIBRARY)");
    return e;
}
void engine_destroy(Engine *e) { if (e) { free(e->tracks); free(e); } }
int  engine_is_real(const Engine *e) { return e->real; }
void engine_idle(Engine *e) { (void)e; }                           /* TODO (real mode): learn track lengths with audio_probe(). It touches the disk, so do NOT
                                                                      * do it on the thread that feeds the sound card (the music would stutter): use a worker thread,
                                                                      * or only a few files per call. */
int  engine_scan_progress(const Engine *e) { (void)e; return 100; }
TrackId engine_find_path(const Engine *e, const char *path) { (void)e; (void)path; return 0; }   /* TODO: needed by playlists and sessions */
void engine_tick(Engine *e, int dt_ms) { (void)e; (void)dt_ms; }  /* TODO: real mode: audio_pump(), audio_status(), detect the end of the track */

/* ── catalogue ── */
int  engine_rows(Engine *e, Tab tab, const Row **rows) { (void)e; (void)tab; *rows = NULL; return 0; }   /* TODO: the heart of the UI */
const Track *engine_track(const Engine *e, TrackId id) { (void)e; (void)id; return NULL; }
int  engine_total_tracks(const Engine *e) { return e->ntracks; }
void engine_set_sort(Engine *e, SortKey key, int descending) { (void)key; (void)descending; todo(e, "sorting"); }
SortKey engine_sort_key(const Engine *e) { (void)e; return SORT_ARTIST; }
int  engine_sort_desc(const Engine *e) { (void)e; return 0; }
int  engine_set_filter(Engine *e, const char *text) { (void)text; todo(e, "search"); return 0; }
const char *engine_filter(const Engine *e) { (void)e; return ""; }
void engine_expand(Engine *e, const Row *row, int expanded) { (void)row; (void)expanded; todo(e, "browse tree"); }

/* ── playback ── */
void engine_play_now(Engine *e, TrackId id) { (void)id; todo(e, "playing a track"); }
void engine_toggle_pause(Engine *e) { todo(e, "pause"); }
void engine_next(Engine *e) { todo(e, "next"); }
void engine_prev(Engine *e) { todo(e, "previous"); }
void engine_toggle_bad_net(Engine *e) { todo(e, "bad network"); }
void engine_seek(Engine *e, int ms) { (void)ms; todo(e, "seek"); }
void engine_seek_rel(Engine *e, int delta_ms) { (void)delta_ms; todo(e, "seek"); }
void engine_set_volume(Engine *e, int percent) { e->volume = percent < 0 ? 0 : percent > 100 ? 100 : percent; if (e->real) audio_set_volume(e->volume); say(e, "Volume %d%%", e->volume); }
int  engine_volume(const Engine *e) { return e->volume; }
void engine_player(const Engine *e, PlayerView *out) { (void)e; memset(out, 0, sizeof *out); out->buf_cap = 64; }
int  engine_history_len(const Engine *e) { (void)e; return 0; }
TrackId engine_history_at(const Engine *e, int k) { (void)e; (void)k; return 0; }

/* ── queue ── */
int  engine_queue_len(const Engine *e) { (void)e; return 0; }
TrackId engine_queue_at(const Engine *e, int i) { (void)e; (void)i; return 0; }
int  engine_is_queued(const Engine *e, TrackId id) { (void)e; (void)id; return 0; }
int  engine_enqueue(Engine *e, TrackId id) { (void)id; todo(e, "queue"); return 0; }
int  engine_play_next(Engine *e, TrackId id) { (void)id; todo(e, "play next"); return 0; }
int  engine_enqueue_node(Engine *e, const Row *row) { (void)row; todo(e, "queue a folder"); return 0; }
void engine_queue_remove(Engine *e, int i) { (void)i; todo(e, "remove from queue"); }
int  engine_queue_move(Engine *e, int i, int delta) { (void)delta; todo(e, "move in queue"); return i; }
void engine_queue_play(Engine *e, int i) { (void)i; todo(e, "play from queue"); }
void engine_queue_clear(Engine *e) { todo(e, "clear queue"); }
void engine_queue_shuffle(Engine *e) { todo(e, "shuffle"); }
int  engine_undo(Engine *e) { todo(e, "undo"); return 0; }

/* ── playlists ── */
int  engine_playlist_new(Engine *e, const char *name) { (void)name; todo(e, "playlists"); return 0; }
int  engine_playlist_select(Engine *e, const char *name) { (void)name; todo(e, "playlists"); return 0; }
int  engine_playlist_delete(Engine *e, const char *name) { (void)name; todo(e, "playlists"); return 0; }
const char *engine_playlist_name(const Engine *e) { (void)e; return "Favorites"; }
int  engine_playlist_count(const Engine *e) { (void)e; return 1; }
const char *engine_playlist_name_at(const Engine *e, int i) { (void)e; (void)i; return "Favorites"; }
int  engine_playlist_enqueue(Engine *e) { todo(e, "playlists"); return 0; }
int  engine_is_favorite(const Engine *e, TrackId id) { (void)e; (void)id; return 0; }
void engine_toggle_favorite(Engine *e, TrackId id) { (void)id; todo(e, "favourites"); }
int  engine_favorite_move(Engine *e, TrackId id, int delta) { (void)e; (void)id; (void)delta; return 0; }

/* ── graph ── */
int  engine_journey_to(Engine *e, TrackId dst) { (void)dst; todo(e, "journey"); return 0; }
int  engine_radio(Engine *e) { todo(e, "radio"); return 0; }

/* ── session ── */
int  engine_session_save(Engine *e) { (void)e; return 0; }          /* TODO: write queue / history / current track to a text file */
void engine_session_clear(Engine *e) { (void)e; }
int  engine_restore_session(Engine *e) { (void)e; return 0; }       /* TODO: read it back; start PAUSED at the saved position */

/* ── feedback line ── */
void engine_notify(Engine *e, const char *text) { say(e, "%s", text); }
const char *engine_message(const Engine *e, unsigned *seq) { if (seq) *seq = e->seq; return e->msg; }
