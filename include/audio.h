/* audio.h — PROVIDED real audio backend (miniaudio underneath).
 *
 *   main thread:  decoder --audio_pump()--> [ PCM ring buffer ] <--callback-- sound card thread
 * The ring buffer is the one from the lectures: one side only moves `tail`, the other only `head`. */
#ifndef AUDIO_H
#define AUDIO_H

typedef struct {
    int position_ms;                 /* what the speakers have actually played   */
    int ring_len, ring_cap;          /* in 20 ms chunks (cap = 64 = 1.28 s)      */
    int ring_head, ring_tail;        /* chunk index of the read / write position */
    int underruns;                   /* times the card wanted sound and the ring was empty */
    int finished;                    /* decoder done and ring drained            */
} AudioStatus;

int  audio_init(int null_backend);                       /* 0 ok; falls back to a silent device if there is no sound card */
int  audio_is_silent(void);
void audio_shutdown(void);
int  audio_probe(const char *path, int *duration_ms);    /* 0 ok: can we decode it, and how long is it? */
int  audio_load(const char *path);                       /* 0 ok */
void audio_set_playing(int on);
void audio_pump(int max_frames);                         /* decode up to max_frames into the ring */
void audio_status(AudioStatus *s);
void audio_set_volume(int percent);
int  audio_seek(int ms);
int  audio_reopen(void);                                 /* brand-new sound stream (used after a glitch, between tracks) */
void audio_set_recover(int on);                          /* 1 (default): reopen the device at the next track after an underrun */
void audio_kick(void);                                   /* stop+start the device: recovers from a device that froze (e.g. after sleep) */

#endif
