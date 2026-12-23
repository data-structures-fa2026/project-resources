/* Engine tests: behaviour of the whole brain, no UI involved. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>
#include "engine.h"

static const Track *row_track(Engine *e, Tab tab, int i) {
    const Row *rows; int n = engine_rows(e, tab, &rows);
    assert(i < n && rows[i].kind == ROW_TRACK);
    return engine_track(e, rows[i].id);
}

static void test_catalogue(void) {
    Engine *e = engine_create(1, 1500);
    assert(engine_total_tracks(e) == 1500);
    const Row *rows;
    assert(engine_rows(e, TAB_LIBRARY, &rows) == 1500);

    engine_set_sort(e, SORT_DURATION, 0);                       /* sorted views really are sorted */
    engine_rows(e, TAB_LIBRARY, &rows);
    for (int i = 1; i < 1500; i++) assert(engine_track(e, rows[i - 1].id)->duration_s <= engine_track(e, rows[i].id)->duration_s);

    engine_set_sort(e, SORT_ARTIST, 0);                         /* artist, then album, then track number */
    engine_rows(e, TAB_LIBRARY, &rows);
    for (int i = 1; i < 1500; i++) {
        const Track *a = engine_track(e, rows[i - 1].id), *b = engine_track(e, rows[i].id);
        int c = strcasecmp(a->artist, b->artist);
        if (!c) c = strcasecmp(a->album, b->album);
        if (!c) c = a->track_no - b->track_no;
        assert(c <= 0);
    }

    int all = engine_total_tracks(e);                           /* search */
    int m = engine_set_filter(e, "mid");
    assert(m > 0 && m < all);
    engine_rows(e, TAB_LIBRARY, &rows);
    for (int i = 0; i < m; i++) {
        const Track *t = engine_track(e, rows[i].id);
        char all_text[160]; snprintf(all_text, sizeof all_text, "%s %s %s", t->title, t->artist, t->album);
        assert(strcasestr(all_text, "mid"));
    }
    int r = engine_set_filter(e, "2:30-3:00");                  /* duration range */
    engine_rows(e, TAB_LIBRARY, &rows);
    assert(r > 0);
    for (int i = 0; i < r; i++) { int d = engine_track(e, rows[i].id)->duration_s; assert(d >= 150 && d <= 180); }
    assert(engine_set_filter(e, "2:99") == -1);                 /* bad syntax is reported */
    assert(engine_set_filter(e, "") == all);
    engine_destroy(e);
}

static void test_queue_and_undo(void) {
    Engine *e = engine_create(2, 800);
    const Track *a = row_track(e, TAB_LIBRARY, 0), *b = row_track(e, TAB_LIBRARY, 1), *c = row_track(e, TAB_LIBRARY, 2), *d = row_track(e, TAB_LIBRARY, 3);
    engine_play_now(e, a->id);
    assert(engine_enqueue(e, b->id) && engine_enqueue(e, c->id));
    assert(!engine_enqueue(e, b->id));                          /* duplicates refused (hash set) */
    assert(!engine_enqueue(e, a->id));                          /* ... and so is the playing track */
    assert(engine_play_next(e, d->id));
    assert(engine_queue_len(e) == 3 && engine_queue_at(e, 0) == d->id && engine_queue_at(e, 2) == c->id);

    assert(engine_undo(e) && engine_queue_len(e) == 2 && !engine_is_queued(e, d->id));   /* undo play-next */
    engine_queue_remove(e, 0);                                                           /* removes b */
    assert(engine_queue_len(e) == 1 && !engine_is_queued(e, b->id));
    assert(engine_undo(e) && engine_queue_at(e, 0) == b->id);                            /* back at index 0 */

    engine_queue_shuffle(e);
    assert(engine_queue_len(e) == 2 && engine_is_queued(e, b->id) && engine_is_queued(e, c->id));
    assert(engine_undo(e) && engine_queue_at(e, 0) == b->id && engine_queue_at(e, 1) == c->id);

    engine_queue_clear(e); assert(engine_queue_len(e) == 0);
    assert(engine_undo(e) && engine_queue_len(e) == 2);
    engine_destroy(e);
}

static void test_playback(void) {
    Engine *e = engine_create(3, 600);
    const Track *a = row_track(e, TAB_LIBRARY, 0), *b = row_track(e, TAB_LIBRARY, 1);
    int a_plays = a->plays;
    engine_play_now(e, a->id); engine_enqueue(e, b->id);
    PlayerView pv; engine_player(e, &pv);
    assert(pv.now == a->id && pv.buffering && pv.position_ms == 0);
    engine_tick(e, 1500);                                       /* buffer fills, playback starts */
    engine_player(e, &pv);
    assert(!pv.buffering && pv.position_ms > 0 && pv.buf_len > 0);
    engine_toggle_pause(e); int p0 = pv.position_ms; engine_tick(e, 3000); engine_player(e, &pv);
    assert(pv.position_ms == p0);                               /* paused really stops the clock */
    engine_toggle_pause(e);
    for (int i = 0; i < 400; i++) engine_tick(e, 1000);         /* ~6.7 minutes: both tracks finish */
    engine_player(e, &pv);
    assert(engine_track(e, a->id)->plays == a_plays + 1);
    assert(engine_history_len(e) >= 2 && engine_history_at(e, 0) != 0);
    assert(pv.now != 0);                                        /* queue ran dry -> radio kept the music going */
    engine_destroy(e);

    e = engine_create(3, 600);                                  /* previous: history stack */
    a = row_track(e, TAB_LIBRARY, 0); b = row_track(e, TAB_LIBRARY, 1);
    engine_play_now(e, a->id); engine_play_now(e, b->id);
    engine_prev(e); engine_player(e, &pv);
    assert(pv.now == a->id && engine_is_queued(e, b->id));      /* b waits at the front of the queue */
    engine_next(e); engine_player(e, &pv); assert(pv.now == b->id);
    engine_destroy(e);
}

static void test_ring_underrun(void) {
    Engine *e = engine_create(4, 600);
    engine_toggle_bad_net(e);
    engine_play_now(e, row_track(e, TAB_LIBRARY, 0)->id);
    PlayerView pv;
    for (int i = 0; i < 120; i++) engine_tick(e, 1000);
    engine_player(e, &pv);
    assert(pv.underruns > 0);                                   /* a flaky network really does starve the buffer */
    engine_destroy(e);
}

static void test_graph_features(void) {
    for (uint32_t seed = 1; seed <= 12; seed++) {               /* the graph must always be connected */
        Engine *e = engine_create(seed, 2000);
        const Track *a = row_track(e, TAB_LIBRARY, 0), *z = row_track(e, TAB_LIBRARY, 1999);
        engine_play_now(e, a->id);
        int n = engine_journey_to(e, z->id);
        assert(n >= 2);
        assert(engine_queue_at(e, engine_queue_len(e) - 1) == z->id);   /* the journey ends exactly there */
        assert(engine_undo(e) && engine_queue_len(e) == 0);
        assert(engine_radio(e) == 10);
        engine_destroy(e);
    }
}

static void test_browse_and_favorites(void) {
    Engine *e = engine_create(5, 700);
    const Row *rows; int n = engine_rows(e, TAB_BROWSE, &rows);
    assert(n > 5 && rows[0].kind == ROW_ARTIST && !rows[0].expanded);        /* starts collapsed */
    Row first = rows[0];
    engine_expand(e, &first, 1);
    int n2 = engine_rows(e, TAB_BROWSE, &rows);
    assert(n2 > n && rows[1].kind == ROW_ALBUM);
    int added = engine_enqueue_node(e, &first);
    assert(added == first.count && engine_queue_len(e) == added - 1);   /* idle player: the first track starts at once */
    engine_destroy(e);

    e = engine_create(5, 700);
    const Track *a = row_track(e, TAB_LIBRARY, 0), *b = row_track(e, TAB_LIBRARY, 1), *c = row_track(e, TAB_LIBRARY, 2);
    engine_toggle_favorite(e, a->id); engine_toggle_favorite(e, b->id); engine_toggle_favorite(e, c->id);
    assert(engine_is_favorite(e, b->id));
    assert(engine_favorite_move(e, c->id, -1));                  /* a c b */
    assert(row_track(e, TAB_FAVORITES, 1)->id == c->id && row_track(e, TAB_FAVORITES, 2)->id == b->id);
    engine_toggle_favorite(e, a->id);
    assert(!engine_is_favorite(e, a->id) && engine_rows(e, TAB_FAVORITES, &rows) == 2);
    engine_destroy(e);
}

static void test_top(void) {
    Engine *e = engine_create(6, 1000);
    const Row *rows; int n = engine_rows(e, TAB_TOP, &rows);
    assert(n == 25);
    for (int i = 1; i < n; i++) assert(engine_track(e, rows[i - 1].id)->plays >= engine_track(e, rows[i].id)->plays);
    int best = 0;                                               /* brute force agrees with the heap */
    engine_set_sort(e, SORT_PLAYS, 1);
    engine_rows(e, TAB_LIBRARY, &rows); best = engine_track(e, rows[0].id)->plays;
    engine_rows(e, TAB_TOP, &rows); assert(engine_track(e, rows[0].id)->plays == best);
    engine_destroy(e);
}

typedef struct { const char *name; void (*fn)(void); } Feature;
int main(void) {
    static const Feature F[] = {
        { "catalogue: sort, search words, duration range", test_catalogue }, { "queue, undo, no duplicates", test_queue_and_undo },
        { "playback, history, previous", test_playback }, { "audio ring buffer under a bad network", test_ring_underrun },
        { "graph: journey and radio", test_graph_features }, { "browse tree and playlists", test_browse_and_favorites },
        { "top 25", test_top } };
    int bad = 0;
    puts("engine features:");
    for (size_t i = 0; i < sizeof F / sizeof *F; i++) {
        fflush(stdout); pid_t p = fork();
        if (!p) { if (!freopen("/dev/null", "w", stderr)) _exit(2); F[i].fn(); _exit(0); }
        int st; waitpid(p, &st, 0);
        int ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
        printf("  [%s] %s\n", ok ? "ok" : "  ", F[i].name);
        bad += !ok;
    }
    printf("%d of %zu features working\n", (int)(sizeof F / sizeof *F) - bad, sizeof F / sizeof *F);
    return bad ? 1 : 0;
}
