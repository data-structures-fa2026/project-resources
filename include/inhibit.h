/* inhibit.h — GIVEN. While music plays, ask the system not to blank the screen or go to sleep. */
#ifndef INHIBIT_H
#define INHIBIT_H
void inhibit_set(int on);     /* call it every frame with "is music playing right now?"; it only acts when the answer changes */
#endif
