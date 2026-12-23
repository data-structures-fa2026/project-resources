/* engine.h — THE CONTRACT between the user interface and the player brain.
 *
 * The shell (the shell/ folder) draws things and reads keys. It never touches a data structure.
 * Everything below is implemented in engine/engine.c on top of the ds/ folder.
 * A student version of the project keeps this file and the shell, and writes the rest. */
#ifndef ENGINE_H
#define ENGINE_H
#include "nava.h"

typedef struct Engine Engine;

typedef enum { TAB_LIBRARY, TAB_BROWSE, TAB_FAVORITES, TAB_TOP, TAB_XRAY, TAB_COUNT } Tab;
typedef enum { SORT_TITLE, SORT_ARTIST, SORT_ALBUM, SORT_DURATION, SORT_PLAYS, SORT_BPM, SORT_COUNT } SortKey;
typedef enum { ROW_TRACK, ROW_ARTIST, ROW_ALBUM, ROW_TEXT } RowKind;

/* One line of a list. The shell asks for the rows of a tab and draws them. */
typedef struct {
    RowKind kind;
    TrackId id;          /* ROW_TRACK: which track                                   */
    void   *node;        /* ROW_ARTIST / ROW_ALBUM: opaque handle, give it back      */
    int     depth;       /* indentation; for ROW_TEXT: 1 = heading                   */
    int     expanded;    /* ROW_ARTIST / ROW_ALBUM                                   */
    int     count;       /* tracks beneath an artist / album                         */
    char    label[112];  /* ROW_ARTIST / ROW_ALBUM / ROW_TEXT                        */
} Row;

/* Everything the "Now playing" box needs. */
typedef struct {
    TrackId now;                       /* 0 = nothing playing */
    int     position_ms, duration_ms;
    int     playing, buffering;
    int     buf_len, buf_cap, buf_head, buf_tail;   /* the audio ring buffer */
    int     underruns, bad_net;
} PlayerView;

/* ── life cycle ── */
Engine *engine_create(uint32_t seed, int ntracks);                         /* demo: fake catalogue, simulated audio */
Engine *engine_create_real(const char *root, char *err, size_t errsz);     /* real: scan a folder for .mp3 .flac .wav */
int     engine_is_real(const Engine *e);
void    engine_idle(Engine *e);                     /* real mode: call every frame; reads track lengths in the background */
int     engine_scan_progress(const Engine *e);      /* 0..100 */
TrackId engine_find_path(const Engine *e, const char *path);
void    engine_destroy(Engine *e);
void    engine_tick(Engine *e, int dt_ms);          /* advance simulated time */

/* ── catalogue ── */
int          engine_rows(Engine *e, Tab tab, const Row **rows);   /* returns row count */
const Track *engine_track(const Engine *e, TrackId id);           /* NULL if unknown   */
int          engine_total_tracks(const Engine *e);
void         engine_set_sort(Engine *e, SortKey key, int descending);
SortKey      engine_sort_key(const Engine *e);
int          engine_sort_desc(const Engine *e);
int          engine_set_filter(Engine *e, const char *text);      /* #matches, or -1 if the range syntax is bad */
const char  *engine_filter(const Engine *e);
void         engine_expand(Engine *e, const Row *row, int expanded);   /* Browse tab: open / close a node */

/* ── playback ── */
void engine_play_now(Engine *e, TrackId id);
void engine_toggle_pause(Engine *e);
void engine_next(Engine *e);
void engine_prev(Engine *e);                        /* restarts the track if >3 s in, else goes back */
void engine_toggle_bad_net(Engine *e);
void engine_seek(Engine *e, int ms);                /* absolute position */
void engine_seek_rel(Engine *e, int delta_ms);
void engine_set_volume(Engine *e, int percent);
int  engine_volume(const Engine *e);
void engine_player(const Engine *e, PlayerView *out);
int  engine_history_len(const Engine *e);
TrackId engine_history_at(const Engine *e, int k);  /* k = 0 is the most recent */

/* ── up-next queue ── */
int     engine_queue_len(const Engine *e);
TrackId engine_queue_at(const Engine *e, int i);
int     engine_is_queued(const Engine *e, TrackId id);
int     engine_enqueue(Engine *e, TrackId id);               /* add at the back; 0 if refused */
int     engine_play_next(Engine *e, TrackId id);             /* add at the front */
int     engine_enqueue_node(Engine *e, const Row *row);      /* a whole artist / album */
void    engine_queue_remove(Engine *e, int i);
int     engine_queue_move(Engine *e, int i, int delta);      /* returns the item's new index */
void    engine_queue_play(Engine *e, int i);
void    engine_queue_clear(Engine *e);
void    engine_queue_shuffle(Engine *e);
int     engine_undo(Engine *e);

/* ── playlists. The active playlist is what the Playlist tab shows; "favourite" = member of the active one.
 *    Playlist 0 is "Favorites". In real mode every change is saved as ~/.local/share/nava/<name>.m3u ── */
int         engine_playlist_new(Engine *e, const char *name);      /* creates and selects it */
int         engine_playlist_select(Engine *e, const char *name);
int         engine_playlist_delete(Engine *e, const char *name);
const char *engine_playlist_name(const Engine *e);
int         engine_playlist_count(const Engine *e);
const char *engine_playlist_name_at(const Engine *e, int i);
int         engine_playlist_enqueue(Engine *e);                    /* whole active playlist -> queue */
int  engine_is_favorite(const Engine *e, TrackId id);
void engine_toggle_favorite(Engine *e, TrackId id);
int  engine_favorite_move(Engine *e, TrackId id, int delta);

/* ── similarity graph ── */
int engine_journey_to(Engine *e, TrackId dst);   /* smooth path from (end of queue | now playing) to dst */
int engine_radio(Engine *e);                     /* BFS: queue the nearest neighbours */

/* ── session: what you were doing when you quit (real mode only; the demo never writes files) ── */
int  engine_session_save(Engine *e);        /* queue, history, current track + position, sort, playlist, volume -> session.txt */
void engine_session_clear(Engine *e);       /* forget it */
int  engine_restore_session(Engine *e);     /* call once, AFTER audio_init. Comes back PAUSED at the saved position. Returns #items restored */

/* ── feedback line ── */
void        engine_notify(Engine *e, const char *text);
const char *engine_message(const Engine *e, unsigned *seq);   /* seq changes whenever there is a new message */

#endif
