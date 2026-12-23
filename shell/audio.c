#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "audio.h"
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#include "../vendor/miniaudio.h"

#define RATE        44100
#define CHUNK       (RATE / 50)                 /* 20 ms of audio, in frames */
#define RING_CHUNKS 64
#define RING_FRAMES (RING_CHUNKS * CHUNK)

static struct {
    ma_context ctx; ma_device dev; ma_mutex mu;
    int up, silent, glitch, recover; ma_device_config cfg;
    ma_decoder dec; int have_dec, dec_done;
    float *ring; size_t head, tail, len;        /* in frames; stereo float samples */
    int playing, in_underrun, underruns; float vol;
    unsigned long long consumed, base;          /* frames played since load / start offset after a seek */
} A;

static void on_audio(ma_device *d, void *out, const void *in, ma_uint32 n) {
    (void)d; (void)in;
    float *o = out; size_t got = 0;
    ma_mutex_lock(&A.mu);
    if (A.playing && A.have_dec) {
        while (got < n && A.len) {              /* consumer: only moves head */
            size_t k = n - got;
            if (k > A.len) k = A.len;
            if (k > RING_FRAMES - A.head) k = RING_FRAMES - A.head;     /* stop at the wrap point */
            for (size_t i = 0; i < k * 2; i++) o[got * 2 + i] = A.ring[A.head * 2 + i] * A.vol;
            A.head = (A.head + k) % RING_FRAMES; A.len -= k; got += k;
        }
        A.consumed += got;
        if (got == n) A.in_underrun = 0;
        else if (!A.dec_done && !A.in_underrun) { A.underruns++; A.in_underrun = 1; A.glitch = 1; }   /* the speakers starved */
    }
    ma_mutex_unlock(&A.mu);
    if (got < n) memset(o + got * 2, 0, (n - got) * 2 * sizeof(float));
}

int audio_init(int null_backend) {
    memset(&A, 0, sizeof A);
    A.vol = 0.8f; A.recover = 1;
    A.ring = malloc((size_t)RING_FRAMES * 2 * sizeof(float));
    if (!A.ring || ma_mutex_init(&A.mu) != MA_SUCCESS) return -1;
    for (int attempt = null_backend ? 1 : 0; attempt < 2; attempt++) {
        ma_backend nb[1] = { ma_backend_null };
        if (ma_context_init(attempt ? nb : NULL, attempt ? 1 : 0, NULL, &A.ctx) != MA_SUCCESS) continue;
        ma_device_config c = ma_device_config_init(ma_device_type_playback);
        c.playback.format = ma_format_f32; c.playback.channels = 2; c.sampleRate = RATE;
        c.dataCallback = on_audio;
        A.cfg = c;
        if (ma_device_init(&A.ctx, &c, &A.dev) == MA_SUCCESS && ma_device_start(&A.dev) == MA_SUCCESS) { A.up = 1; A.silent = attempt; return 0; }
        ma_context_uninit(&A.ctx);
    }
    return -1;
}
int audio_is_silent(void) { return A.silent; }

void audio_shutdown(void) {
    if (A.up) { ma_device_uninit(&A.dev); ma_context_uninit(&A.ctx); }
    if (A.have_dec) ma_decoder_uninit(&A.dec);
    ma_mutex_uninit(&A.mu);
    free(A.ring);
    memset(&A, 0, sizeof A);
}

/* mp3 length WITHOUT decoding: asking the decoder makes it read the whole file (slow, especially on /mnt/c in WSL).
 * Instead read the first frame header: a Xing/Info/VBRI header holds the frame count; otherwise assume constant bitrate. */
static unsigned be32(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int probe_mp3_fast(const char *path, int *ms) {
    static const int BR1[16] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0}, BR2[16] = {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static const int SR[3][3] = {{11025,12000,8000},{0,0,0},{22050,24000,16000}}, SR1[3] = {44100,48000,32000};
    FILE *f = fopen(path, "rb"); if (!f) return -1;
    unsigned char b[4096]; long skip = 0; int rc = -1;
    if (fseek(f, 0, SEEK_END) || ftell(f) < 0) { fclose(f); return -1; }
    long fsize = ftell(f); rewind(f);
    size_t n = fread(b, 1, sizeof b, f);
    if (n >= 10 && !memcmp(b, "ID3", 3)) {
        skip = 10 + (long)((b[6] << 21) | (b[7] << 14) | (b[8] << 7) | b[9]) + ((b[5] & 0x10) ? 10 : 0);
        if (fseek(f, skip, SEEK_SET)) { fclose(f); return -1; }
        n = fread(b, 1, sizeof b, f);
    }
    fclose(f);
    for (size_t i = 0; i + 4 <= n && rc; i++) {
        if (b[i] != 0xFF || (b[i + 1] & 0xE0) != 0xE0) continue;
        int ver = (b[i + 1] >> 3) & 3, layer = (b[i + 1] >> 1) & 3, bri = b[i + 2] >> 4, sri = (b[i + 2] >> 2) & 3;
        if (ver == 1 || layer != 1 || bri == 0 || bri == 15 || sri == 3) continue;       /* only Layer III here; else use the decoder */
        int rate = ver == 3 ? SR1[sri] : SR[ver][sri], kbps = ver == 3 ? BR1[bri] : BR2[bri];
        int mono = ((b[i + 3] >> 6) & 3) == 3, spf = ver == 3 ? 1152 : 576;
        size_t xo = i + 4 + (ver == 3 ? (mono ? 17 : 32) : (mono ? 9 : 17));
        long long frames = 0;
        if (xo + 12 <= n && (!memcmp(b + xo, "Xing", 4) || !memcmp(b + xo, "Info", 4)) && (be32(b + xo + 4) & 1)) frames = be32(b + xo + 8);
        else if (i + 36 + 18 <= n && !memcmp(b + i + 36, "VBRI", 4)) frames = be32(b + i + 36 + 14);
        long long v = frames ? frames * spf * 1000 / rate : (long long)(fsize - skip - (long)i) * 8 / kbps;   /* kbps = bits per ms */
        if (v > 0 && v < 24LL * 3600 * 1000) { *ms = (int)v; rc = 0; }
        break;
    }
    return rc;
}

int audio_probe(const char *path, int *duration_ms) {
    size_t L = strlen(path);
    if (L > 4 && !strcasecmp(path + L - 4, ".mp3") && probe_mp3_fast(path, duration_ms) == 0) return 0;
    ma_decoder d;
    if (ma_decoder_init_file(path, NULL, &d) != MA_SUCCESS) return -1;
    ma_uint64 frames = 0; ma_uint32 rate = 0;
    ma_decoder_get_length_in_pcm_frames(&d, &frames);
    ma_decoder_get_data_format(&d, NULL, NULL, &rate, NULL, 0);
    ma_decoder_uninit(&d);
    if (!frames || !rate) return -1;
    *duration_ms = (int)(frames * 1000 / rate);
    return 0;
}

static void reset_ring(void) { A.head = A.tail = A.len = 0; A.dec_done = 0; A.in_underrun = 1; }   /* in_underrun=1: the empty start is not a glitch */

/* Close and open the sound device again: gives a fresh stream. The sound server (PulseAudio) may have stretched its own
 * buffer after a glitch and keeps it that way; the only way to reset that is a new stream. */
int audio_reopen(void) {
    if (!A.up) return -1;
    ma_device_uninit(&A.dev);                                   /* not under our mutex: it waits for the callback to finish */
    if (ma_device_init(&A.ctx, &A.cfg, &A.dev) != MA_SUCCESS || ma_device_start(&A.dev) != MA_SUCCESS) { A.up = 0; return -1; }
    return 0;
}
void audio_set_recover(int on) { A.recover = on; }

int audio_load(const char *path) {
    if (A.glitch && A.recover) { A.glitch = 0; audio_reopen(); }        /* a glitch happened earlier: start this track on a fresh stream */
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, RATE);      /* decoder converts everything to our format */
    ma_decoder nd;
    if (ma_decoder_init_file(path, &cfg, &nd) != MA_SUCCESS) return -1;
    ma_mutex_lock(&A.mu);
    if (A.have_dec) ma_decoder_uninit(&A.dec);
    A.dec = nd; A.have_dec = 1;
    reset_ring(); A.consumed = A.base = 0;
    ma_mutex_unlock(&A.mu);
    return 0;
}

void audio_set_playing(int on) { ma_mutex_lock(&A.mu); A.playing = on; ma_mutex_unlock(&A.mu); }
void audio_set_volume(int pct) { A.vol = (float)(pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100.0f; }

/* producer: only moves tail.
 * The slow part (reading the file, decoding mp3) happens OUTSIDE the lock, into a small private buffer; the lock is only
 * held for the memcpy into the ring. If we decoded while holding it, the sound card's callback would have to wait for our
 * disk and miss its deadline: a glitch caused by the producer itself. */
void audio_pump(int max_frames) {
    static float tmp[4096 * 2];
    int budget = max_frames;
    while (budget > 0) {
        ma_mutex_lock(&A.mu);
        size_t space = RING_FRAMES - A.len;
        int go = A.have_dec && !A.dec_done && space > 0;
        ma_mutex_unlock(&A.mu);
        if (!go) return;
        size_t k = space < 4096 ? space : 4096;
        if (k > (size_t)budget) k = (size_t)budget;
        ma_uint64 read = 0;
        ma_decoder_read_pcm_frames(&A.dec, tmp, k, &read);       /* only this thread touches the decoder */
        ma_mutex_lock(&A.mu);
        for (size_t i = 0; i < (size_t)read;) {
            size_t seg = RING_FRAMES - A.tail;                  /* contiguous room before the wrap point */
            if (seg > (size_t)read - i) seg = (size_t)read - i;
            memcpy(A.ring + A.tail * 2, tmp + i * 2, seg * 2 * sizeof(float));
            A.tail = (A.tail + seg) % RING_FRAMES; A.len += seg; i += seg;
        }
        if (read < k) A.dec_done = 1;
        ma_mutex_unlock(&A.mu);
        budget -= (int)k;
        if (read < k) return;
    }
}

void audio_status(AudioStatus *s) {
    ma_mutex_lock(&A.mu);
    s->position_ms = (int)((A.base + A.consumed) * 1000 / RATE);
    s->ring_len = (int)(A.len / CHUNK); s->ring_cap = RING_CHUNKS;
    s->ring_head = (int)(A.head / CHUNK); s->ring_tail = (int)(A.tail / CHUNK);
    s->underruns = A.underruns;
    s->finished = A.have_dec && A.dec_done && A.len == 0;
    ma_mutex_unlock(&A.mu);
}

int audio_seek(int ms) {
    int rc = -1;
    ma_mutex_lock(&A.mu);
    if (A.have_dec && ma_decoder_seek_to_pcm_frame(&A.dec, (ma_uint64)ms * RATE / 1000) == MA_SUCCESS) {
        reset_ring(); A.consumed = 0; A.base = (unsigned long long)ms * RATE / 1000; rc = 0;
    }
    ma_mutex_unlock(&A.mu);
    return rc;
}

void audio_kick(void) { if (A.up) { ma_device_stop(&A.dev); ma_device_start(&A.dev); } }   /* not under the mutex: stop waits for the callback */
