/* ui.h — the shell's user interface. PROVIDED: it only talks to engine.h. */
#ifndef UI_H
#define UI_H
#include <stdio.h>
#include "engine.h"

enum { K_NONE = 0, K_UP = 1000, K_DOWN, K_LEFT, K_RIGHT, K_PGUP, K_PGDN, K_HOME, K_END, K_ENTER, K_ESC, K_TAB, K_BACKSPACE, K_DELETE };

typedef struct UI UI;
UI  *ui_create(Engine *e, int cols, int rows);
void ui_destroy(UI *u);
void ui_resize(UI *u, int cols, int rows);
void ui_key(UI *u, int key);
void ui_tick(UI *u, int real_dt_ms);            /* real time; the UI scales it by the speed setting */
void ui_render(UI *u);                          /* draw into the cell grid */
int  ui_wants_quit(const UI *u);
void ui_flush(UI *u, int fd);                   /* write the grid as ANSI/truecolor (only changed lines) */
void ui_dump_text(const UI *u, FILE *out);      /* write the grid as plain text (golden tests) */
#endif
