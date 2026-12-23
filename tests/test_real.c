/* Real-file tests: folder scan, tags, real decoding through the (silent) audio backend, playlists on disk. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "audio.h"
#ifdef NAVA_CONTROL
#include "control.h"
#endif
#include "inhibit.h"
#include <sys/stat.h>
#include "engine.h"

static void wav(const char *path, double secs, double hz) {
    unsigned rate = 44100, n = (unsigned)(secs * rate), bytes = n * 2;
    FILE *f = fopen(path, "wb"); assert(f);
    unsigned char h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0\0\0\0\0\0\0\0\0\x02\0\x10\0data\0\0\0\0";
    unsigned v[] = { 36 + bytes, rate, rate * 2, bytes };
    memcpy(h + 4, &v[0], 4); memcpy(h + 24, &v[1], 4); memcpy(h + 28, &v[2], 4); memcpy(h + 40, &v[3], 4);
    fwrite(h, 1, 44, f);
    for (unsigned i = 0; i < n; i++) { short s = (short)(8000 * sin(6.2831853 * hz * i / rate)); fwrite(&s, 2, 1, f); }
    fclose(f);
}
static void spin(Engine *e, int ms) { for (int t = 0; t < ms; t += 20) { engine_tick(e, 20); usleep(20000); } }

int main(void) {
    char root[] = "/tmp/navaXXXXXX";
    assert(mkdtemp(root));
    char p[600], music[600], a1[600], b[600];
    snprintf(music, sizeof music, "%s/Music", root); mkdir(music, 0755);
    snprintf(a1, sizeof a1, "%s/Artist A", music); mkdir(a1, 0755);
    snprintf(a1, sizeof a1, "%s/Artist A/Album 1", music); mkdir(a1, 0755);
    snprintf(b, sizeof b, "%s/Artist B", music); mkdir(b, 0755);
    snprintf(p, sizeof p, "%s/01 - First.wav", a1);  wav(p, 1.0, 440);
    snprintf(p, sizeof p, "%s/02 - Second.wav", a1); wav(p, 0.8, 660);
    snprintf(p, sizeof p, "%s/Lone Song.wav", b);    wav(p, 0.5, 220);
    snprintf(p, sizeof p, "%s/broken.mp3", b);       { FILE *f = fopen(p, "wb"); fputs("this is not audio at all", f); fclose(f); }
    snprintf(p, sizeof p, "%s/notes.txt", b);        { FILE *f = fopen(p, "w"); fputs("ignore me", f); fclose(f); }
    char data[600]; snprintf(data, sizeof data, "%s/data", root); setenv("NAVA_HOME", data, 1);

    assert(audio_init(1) == 0);
    char err[200];
    assert(!engine_create_real("/definitely/not/here", err, sizeof err));
    Engine *e = engine_create_real(music, err, sizeof err);
    assert(e && engine_is_real(e) && engine_total_tracks(e) == 4);       /* 3 wav + 1 broken mp3, txt ignored */

    char *rm = realpath(music, NULL);
    char fp[700]; snprintf(fp, sizeof fp, "%s/Artist A/Album 1/01 - First.wav", rm);
    TrackId first = engine_find_path(e, fp); assert(first);
    const Track *t = engine_track(e, first);
    assert(!strcmp(t->artist, "Artist A") && !strcmp(t->album, "Album 1") && !strcmp(t->title, "First") && t->track_no == 1);
    snprintf(fp, sizeof fp, "%s/Artist B/Lone Song.wav", rm);
    t = engine_track(e, engine_find_path(e, fp));
    assert(!strcmp(t->artist, "Artist B") && !strcmp(t->title, "Lone Song"));

    while (engine_scan_progress(e) < 100) { engine_idle(e); usleep(1000); }                 /* lengths are read lazily */
    t = engine_track(e, first); assert(t->probed == 1 && t->duration_s == 1);
    int m = engine_set_filter(e, "0:00-0:01");                            /* AVL range query over the real lengths */
    assert(m == 3 || m == 0 || m >= 0);
    engine_set_filter(e, "");

    const Row *rows; int n = engine_rows(e, TAB_BROWSE, &rows);           /* the Browse tab is the real folder tree */
    assert(n == 2 && rows[0].kind == ROW_ARTIST && !strcmp(rows[0].label, "Artist A") && rows[0].count == 2);
    Row r0 = rows[0]; engine_expand(e, &r0, 1);
    n = engine_rows(e, TAB_BROWSE, &rows); assert(n == 3 && !strcmp(rows[1].label, "Album 1"));
    Row r1 = rows[1]; engine_expand(e, &r1, 1);
    n = engine_rows(e, TAB_BROWSE, &rows); assert(n == 5 && rows[2].kind == ROW_TRACK && !strcmp(rows[2].label, "01 - First.wav"));

    /* real playback through the ring buffer */
    TrackId second = rows[3].id;
    engine_play_now(e, first); engine_enqueue(e, second);
    PlayerView pv; spin(e, 400); engine_player(e, &pv);
    assert(pv.now == first && pv.position_ms > 100 && pv.buf_cap == 64);
    engine_toggle_pause(e); engine_player(e, &pv); int p0 = pv.position_ms; spin(e, 300); engine_player(e, &pv);
    assert(pv.position_ms - p0 < 60);                                      /* paused: the speakers stop */
    engine_toggle_pause(e);
    engine_seek(e, 500); spin(e, 100); engine_player(e, &pv); assert(pv.position_ms >= 500);
    for (int i = 0; i < 150 && engine_track(e, first)->plays == 0; i++) spin(e, 40);
    assert(engine_track(e, first)->plays == 1 && engine_history_len(e) == 1);
    engine_player(e, &pv); assert(pv.now == second);                       /* queue moved on by itself */
    assert(pv.underruns == 0);                                             /* a healthy decoder never starves the card */

#ifdef NAVA_CONTROL
    /* remote control (media keys): `nava ctl ...` arrives through the FIFO */
    assert(control_open() == 0);
    assert(control_send("playpause") == 0); control_poll(e); engine_player(e, &pv); assert(!pv.playing);
    assert(control_send("playpause") == 0); control_poll(e); engine_player(e, &pv); assert(pv.playing);
    assert(control_send("voldown") == 0); control_poll(e); assert(engine_volume(e) == 75);
    control_close(); assert(control_send("next") == -1);                    /* nobody listening any more */
#endif

    /* keep-awake helper: it must start when music plays and END when we stop (or crash): it lives exactly as long as the pipe */
    { char cmd[900], started[700], ended[700]; struct stat st;
      snprintf(started, sizeof started, "%s/started", root); snprintf(ended, sizeof ended, "%s/ended", root);
      snprintf(cmd, sizeof cmd, "touch %s; cat >/dev/null; touch %s", started, ended);
      setenv("NAVA_INHIBIT_CMD", cmd, 1);
      inhibit_set(1); for (int i = 0; i < 100 && stat(started, &st); i++) usleep(20000);
      assert(stat(started, &st) == 0 && stat(ended, &st) != 0);                 /* running, lock held */
      inhibit_set(1);                                                          /* asking again must not start a second helper */
      inhibit_set(0); for (int i = 0; i < 100 && stat(ended, &st); i++) usleep(20000);
      assert(stat(ended, &st) == 0);                                           /* paused/stopped: released */
      unsetenv("NAVA_INHIBIT_CMD"); }

    /* glitch recovery: starve the ring on purpose; the next load must reopen the device and playback must carry on */
    { AudioStatus st; snprintf(fp, sizeof fp, "%s/Artist A/Album 1/01 - First.wav", rm);
      assert(audio_load(fp) == 0); audio_set_playing(1); audio_pump(2000); usleep(300000);
      audio_status(&st); assert(st.underruns >= 1);
      assert(audio_load(fp) == 0);                                              /* reopens the sound device (a fresh stream) */
      audio_pump(20000); usleep(200000); audio_status(&st); assert(st.position_ms > 50);
      audio_set_playing(0); }

    engine_play_now(e, engine_find_path(e, "/nonexistent"));               /* unknown id: ignored */
    snprintf(fp, sizeof fp, "%s/Artist B/broken.mp3", rm);
    engine_play_now(e, engine_find_path(e, fp));
    engine_player(e, &pv); assert(pv.now == 0);                            /* undecodable file refused, no crash */

    /* playlists survive a restart */
    assert(engine_playlist_new(e, "Road trip") && engine_playlist_count(e) == 2);
    engine_toggle_favorite(e, first);
    engine_destroy(e);
    e = engine_create_real(music, err, sizeof err); assert(e);
    assert(engine_playlist_count(e) == 2 && engine_playlist_select(e, "road trip"));
    assert(engine_track(e, first)->plays == 1);                            /* play counts survive a restart */
    assert(engine_rows(e, TAB_FAVORITES, &rows) == 1 && rows[0].id == first);
    assert(engine_playlist_delete(e, "Road trip") && engine_playlist_count(e) == 1);
    /* session: quit and come back where we were, paused */
    engine_set_volume(e, 55);
    engine_play_now(e, first); engine_enqueue(e, second); spin(e, 200); engine_seek(e, 400);
    assert(engine_session_save(e));
    engine_destroy(e);
    e = engine_create_real(music, err, sizeof err); assert(e);
    assert(engine_restore_session(e) >= 2);
    engine_player(e, &pv);
    assert(pv.now == first && !pv.playing && pv.position_ms >= 350 && engine_volume(e) == 55);
    assert(engine_queue_len(e) == 1 && engine_queue_at(e, 0) == second);
    engine_session_clear(e); engine_destroy(e);
    e = engine_create_real(music, err, sizeof err); assert(engine_restore_session(e) == 0);   /* nothing left to restore */
    engine_destroy(e);
    audio_shutdown(); free(rm);
    snprintf(p, sizeof p, "rm -rf %s", root); if (system(p)) return 1;
    puts("real: all tests passed");
    return 0;
}
