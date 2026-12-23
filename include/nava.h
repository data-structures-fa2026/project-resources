/* nava.h — shared types. */
#ifndef NAVA_H
#define NAVA_H
#include <stddef.h>
#include <stdint.h>

/* Opaque 32-bit track handle (think "Spotify URI"). NOT an array index:
 * you have to look it up — that is what the hash table is for. */
typedef uint32_t TrackId;

typedef struct {
    TrackId id;
    char    title[48];
    char    artist[40];
    char    album[48];
    int     track_no;
    int     duration_s;
    int     bpm;
    int     energy;      /* 0..100 */
    int     genre;       /* index into GENRE_NAMES */
    int     plays;
    int     probed;      /* real files: 0 = not looked at yet, 1 = playable, 2 = cannot decode */
    char    path[400];   /* real files: absolute path; empty for the demo catalogue */
} Track;

#define GENRE_COUNT 8
extern const char *const GENRE_NAMES[GENRE_COUNT];

/* Tiny deterministic RNG (xorshift64*), so every run with the same seed is identical. */
typedef struct { uint64_t s; } Rng;
void     rng_seed(Rng *r, uint64_t seed);
uint32_t rng_next(Rng *r);
uint32_t rng_below(Rng *r, uint32_t n);     /* unbiased, 0..n-1 */

/* Provided: generates a deterministic fake music catalogue. Caller frees. */
Track *dataset_generate(uint32_t seed, int target, int *n_out);

#endif
