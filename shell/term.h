#ifndef TERM_H
#define TERM_H
void term_init(void);                       /* raw mode + alternate screen */
void term_init_plain(void);                 /* raw keys on the normal screen (console player) */
void term_restore(void);
void term_size(int *cols, int *rows);
int  term_read_key(int timeout_ms);         /* K_* code, a plain char, or 0 on timeout */
int  term_should_quit(void);                /* SIGTERM seen */
#endif
