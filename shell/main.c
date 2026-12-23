/* main.c — interactive loop, plus a scripted headless mode used by the golden tests. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "audio.h"
#ifdef NAVA_CONTROL
#include "control.h"
#endif
#include "inhibit.h"
#include "engine.h"
#include "term.h"
#include "ui.h"

static long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000L + t.tv_nsec / 1000000L; }

static const struct { const char *name; int key; } KEYNAMES[] = {
    {"Enter", K_ENTER}, {"Esc", K_ESC}, {"Tab", K_TAB}, {"Up", K_UP}, {"Down", K_DOWN}, {"Left", K_LEFT}, {"Right", K_RIGHT},
    {"PgUp", K_PGUP}, {"PgDn", K_PGDN}, {"Home", K_HOME}, {"End", K_END}, {"BS", K_BACKSPACE}, {"Space", ' '} };

static void feed(UI *u, const char *s) {                    /* "ab<Enter>c" -> keys */
    while (*s) {
        if (*s == '<') {
            const char *end = strchr(s, '>');
            if (end) for (size_t i = 0; i < sizeof KEYNAMES / sizeof *KEYNAMES; i++)
                if (strlen(KEYNAMES[i].name) == (size_t)(end - s - 1) && !strncmp(s + 1, KEYNAMES[i].name, (size_t)(end - s - 1))) { ui_key(u, KEYNAMES[i].key); s = end + 1; goto next; }
        }
        ui_key(u, (unsigned char)*s++);
    next:;
    }
}

static int run_script(Engine *e, const char *path, int cols, int rows) {
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 1; }
    UI *u = ui_create(e, cols, rows);
    char line[512]; int shots = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (!*line || *line == '#') continue;
        if (!strncmp(line, "keys ", 5)) feed(u, line + 5);
        else if (!strncmp(line, "wait ", 5)) { int ms = atoi(line + 5); while (ms > 0) { int d = ms > 500 ? 500 : ms; ui_tick(u, d); ms -= d; } }
        else if (!strncmp(line, "show", 4)) { ui_render(u); printf("### %s\n", line[4] ? line + 5 : "frame"); ui_dump_text(u, stdout); shots++; }
        else { fprintf(stderr, "bad script line: %s\n", line); return 1; }
    }
    fclose(f); ui_destroy(u);
    return 0;
}

/* `nava play PATH`: a plain console player, no full-screen UI. */
static int console_player(Engine *e, const char *path) {
    TrackId first = engine_find_path(e, path);
    const Row *rows; int n = engine_rows(e, TAB_LIBRARY, &rows);
    for (int i = 0; i < n; i++) engine_enqueue(e, rows[i].id);
    if (first) engine_play_now(e, first);
    term_init_plain();
    printf("nava console player   [space] pause  [n]ext  [p]rev  [+/-] volume  [</>] seek  [q]uit\n");
    long last = now_ms();
    for (;;) {
        int k = term_read_key(50);
        if (k == 'q' || term_should_quit()) break;
        if (k == ' ') engine_toggle_pause(e); else if (k == 'n') engine_next(e); else if (k == 'p') engine_prev(e);
        else if (k == '+') engine_set_volume(e, engine_volume(e) + 5); else if (k == '-') engine_set_volume(e, engine_volume(e) - 5);
        else if (k == '>') engine_seek_rel(e, 10000); else if (k == '<') engine_seek_rel(e, -10000);
        long t = now_ms(); engine_tick(e, (int)(t - last)); last = t; engine_idle(e);
#ifdef NAVA_CONTROL
        control_poll(e);
#endif
        PlayerView pv; engine_player(e, &pv);
        inhibit_set(pv.now && pv.playing);
        const Track *tr = pv.now ? engine_track(e, pv.now) : NULL;
        if (!tr) { printf("\r\x1b[Kfinished.\n"); break; }
        printf("\r\x1b[K%s %s - %s   %d:%02d / %d:%02d   vol %d%%", pv.buffering ? "..." : pv.playing ? ">" : "||", tr->artist, tr->title,
               pv.position_ms / 60000, pv.position_ms / 1000 % 60, pv.duration_ms / 60000, pv.duration_ms / 1000 % 60, engine_volume(e));
        fflush(stdout);
    }
    term_restore();
    inhibit_set(0);
#ifdef NAVA_CONTROL
    control_close();
#endif
    printf("\n");
    return 0;
}

static int list_library(Engine *e) {                           /* `nava ls PATH` */
    while (engine_scan_progress(e) < 100) { engine_idle(e); usleep(2000); }
    const Row *rows; int n = engine_rows(e, TAB_LIBRARY, &rows);
    for (int i = 0; i < n; i++) {
        const Track *t = engine_track(e, rows[i].id);
        printf("%-28.28s | %-28.28s | %-34.34s | %d:%02d\n", t->artist, t->album, t->title, t->duration_s / 60, t->duration_s % 60);
    }
    printf("%d tracks\n", n);
    return 0;
}

int main(int argc, char **argv) {
#ifdef NAVA_CONTROL
    if (argc >= 2 && !strcmp(argv[1], "ctl")) {                      /* nava ctl next: talk to a running player */
        if (argc < 3) { fprintf(stderr, "usage: nava ctl playpause|play|pause|next|prev|volup|voldown\n"); return 2; }
        if (control_send(argv[2])) { fprintf(stderr, "nava is not running\n"); return 1; }
        return 0;
    }
#endif
    uint32_t seed = 1; int tracks = 2000, cols = 110, rows = 34, demo = 0, null_audio = 0;
    const char *script = NULL, *path = NULL, *cmd = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--seed") && i + 1 < argc) seed = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--tracks") && i + 1 < argc) tracks = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) script = argv[++i];
        else if (!strcmp(argv[i], "--cols") && i + 1 < argc) cols = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--rows") && i + 1 < argc) rows = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--demo")) demo = 1;
        else if (!strcmp(argv[i], "--null-audio")) null_audio = 1;
        else if (!cmd && (!strcmp(argv[i], "play") || !strcmp(argv[i], "ls"))) cmd = argv[i];
        else if (!path && argv[i][0] != '-') path = argv[i];
        else { fprintf(stderr, "usage: nava [FOLDER]              full-screen player (default folder: ~/Music)\n"
#ifdef NAVA_CONTROL
                               "       nava ctl CMD              control a running player: playpause play pause next prev volup voldown\n"
#endif
                               "       nava play FILE|FOLDER     console player\n       nava ls FOLDER            list what was found\n"
                               "       nava --demo               fake catalogue, simulated audio\n       options: --null-audio  --seed N --tracks N --script FILE --cols C --rows R\n"); return 2; }
    }
    Engine *e;
    if (demo) e = engine_create(seed, tracks);
    else {
        char err[300], def[512], dirbuf[512]; const char *root = path;
        if (!root) { const char *h = getenv("HOME"); snprintf(def, sizeof def, "%s/Music", h ? h : "."); root = def; }
        struct stat st;
        if (cmd && !strcmp(cmd, "play") && path && !stat(path, &st) && S_ISREG(st.st_mode)) {      /* a single file: use its folder */
            char rp[PATH_MAX]; if (realpath(path, rp)) { snprintf(dirbuf, sizeof dirbuf, "%s", rp); char *sl = strrchr(dirbuf, '/'); if (sl) *sl = 0; root = dirbuf; static char filepath[PATH_MAX]; snprintf(filepath, sizeof filepath, "%s", rp); path = filepath; }
        }
        e = engine_create_real(root, err, sizeof err);
        if (!e) { fprintf(stderr, "nava: %s\n(try:  nava /path/to/music   or   nava --demo)\n", err); return 1; }
        if (cmd && !strcmp(cmd, "ls")) { int rc = list_library(e); engine_destroy(e); return rc; }
        if (!script || cmd) {
            if (audio_init(null_audio)) { fprintf(stderr, "nava: cannot start audio\n"); engine_destroy(e); return 1; }
            if (audio_is_silent() && !null_audio) fprintf(stderr, "nava: no sound card found - running silently\n");
        }
        if (!script && !cmd) engine_restore_session(e);        /* come back where you left off (paused) */
#ifdef NAVA_CONTROL
        if (!script) control_open();                           /* media keys: `nava ctl ...` */
#endif
    }
    if (cmd && !strcmp(cmd, "play")) { int rc = console_player(e, path ? path : ""); audio_shutdown(); engine_destroy(e); return rc; }
    if (script) { int rc = run_script(e, script, cols, rows); engine_destroy(e); return rc; }

    term_init();
    term_size(&cols, &rows);
    UI *u = ui_create(e, cols, rows);
    long last = now_ms();
    while (!ui_wants_quit(u) && !term_should_quit()) {
        int k = term_read_key(40);
        long t = now_ms(); int dt = (int)(t - last); last = t;
        if (dt > 250) dt = 250;                       /* after sleep / stall: do not simulate the missing hour */
        for (; k; k = term_read_key(0)) ui_key(u, k);
        term_size(&cols, &rows); ui_resize(u, cols, rows);
        engine_idle(e);
#ifdef NAVA_CONTROL
        control_poll(e);
#endif
        if (!demo) { PlayerView pv; engine_player(e, &pv); inhibit_set(pv.now && pv.playing); }   /* playing music keeps the screen and the PC awake */
        ui_tick(u, dt); ui_render(u); ui_flush(u, 1);
    }
    if (term_should_quit() && !demo) engine_session_save(e);      /* killed from outside (SIGTERM / terminal closed): still keep the session */
    ui_destroy(u); term_restore();
    inhibit_set(0);
#ifdef NAVA_CONTROL
    control_close();
#endif
    if (!demo) audio_shutdown();
    engine_destroy(e);
    return 0;
}
