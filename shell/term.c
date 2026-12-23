#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#include "term.h"
#include "ui.h"

static struct termios orig;
static int active;
static volatile sig_atomic_t quit_flag;

static void on_term(int s) { (void)s; quit_flag = 1; }
int term_should_quit(void) { return quit_flag; }

void term_restore(void) {
    if (!active) return;
    const char *s = active == 2 ? "\x1b[0m" : "\x1b[0m\x1b[?25h\x1b[?1049l";
    active = 0;
    if (write(1, s, strlen(s)) < 0) { }
    tcsetattr(0, TCSAFLUSH, &orig);
}

void term_init(void) {
    tcgetattr(0, &orig);
    struct termios raw = orig;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_iflag &= ~(tcflag_t)(IXON | ICRNL | INLCR | ISTRIP | BRKINT);
    raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0;
    tcsetattr(0, TCSAFLUSH, &raw);
    active = 1;
    atexit(term_restore);
    signal(SIGTERM, on_term); signal(SIGHUP, on_term);
    const char *s = "\x1b[?1049h\x1b[?25l\x1b[2J";
    if (write(1, s, strlen(s)) < 0) { }
}

void term_init_plain(void) {                       /* raw keys, but stay on the normal screen */
    tcgetattr(0, &orig);
    struct termios raw = orig;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG | IEXTEN);
    raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0;
    tcsetattr(0, TCSAFLUSH, &raw);
    active = 2;
    atexit(term_restore);
    signal(SIGTERM, on_term);
}

void term_size(int *cols, int *rows) {
    struct winsize w;
    if (ioctl(1, TIOCGWINSZ, &w) == 0 && w.ws_col > 0) { *cols = w.ws_col; *rows = w.ws_row; }
    else { *cols = 80; *rows = 24; }
}

static unsigned char buf[64];
static int blen, bpos;

int term_read_key(int timeout_ms) {
    if (bpos >= blen) {
        struct pollfd p = { 0, POLLIN, 0 };
        if (poll(&p, 1, timeout_ms) <= 0) return 0;
        ssize_t n = read(0, buf, sizeof buf);
        if (n <= 0) return 0;
        blen = (int)n; bpos = 0;
    }
    int c = buf[bpos++];
    if (c == 3) return 'q';                                    /* Ctrl-C */
    if (c == '\r' || c == '\n') return K_ENTER;
    if (c == '\t') return K_TAB;
    if (c == 127 || c == 8) return K_BACKSPACE;
    if (c != 27) return c >= 32 && c < 127 ? c : 0;
    if (bpos >= blen) return K_ESC;                            /* a lone ESC */
    if (buf[bpos] != '[' && buf[bpos] != 'O') return K_ESC;
    bpos++;
    int num = 0, final = 0;
    while (bpos < blen) {
        int b = buf[bpos++];
        if ((b >= '0' && b <= '9')) num = num * 10 + (b - '0');
        else if (b == ';') num = 0;
        else { final = b; break; }
    }
    switch (final) {
    case 'A': return K_UP;   case 'B': return K_DOWN;  case 'C': return K_RIGHT; case 'D': return K_LEFT;
    case 'H': return K_HOME; case 'F': return K_END;
    case '~': switch (num) { case 1: case 7: return K_HOME; case 4: case 8: return K_END; case 3: return K_DELETE; case 5: return K_PGUP; case 6: return K_PGDN; }
    }
    return 0;
}
