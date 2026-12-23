/* dataset.c — PROVIDED. Deterministic fake catalogue: artists -> albums -> tracks.
 * Tracks of one artist cluster around the same tempo/energy, and genres overlap, so the
 * "similar songs" graph has a nice shape. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nava.h"

const char *const GENRE_NAMES[GENRE_COUNT] = { "Ambient", "Jazz", "Folk", "Hip-Hop", "Pop", "Rock", "House", "Techno" };
static const int G_BPM[GENRE_COUNT] = {  70,  95, 100,  90, 115, 125, 124, 138 };
static const int G_EN [GENRE_COUNT] = {  15,  38,  30,  70,  65,  78,  85,  92 };

void rng_seed(Rng *r, uint64_t seed) {
    r->s = (seed + 1) * 0x9E3779B97F4A7C15ULL;
    if (!r->s) r->s = 1;
    for (int i = 0; i < 4; i++) rng_next(r);
}
uint32_t rng_next(Rng *r) {
    uint64_t x = r->s;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    r->s = x;
    return (uint32_t)((x * 0x2545F4914F6CDD1DULL) >> 32);
}
uint32_t rng_below(Rng *r, uint32_t n) {
    uint32_t t = (0u - n) % n, x;                 /* rejection sampling => no modulo bias */
    do x = rng_next(r); while (x < t);
    return x % n;
}

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static const char *ADJ[] = {"Midnight","Golden","Silent","Electric","Velvet","Paper","Neon","Hollow","Crimson","Faded","Lunar","Wild",
    "Gentle","Broken","Burning","Distant","Frozen","Glass","Hidden","Iron","Jade","Kind","Lost","Marble","Narrow","Pale","Quiet","Rusty",
    "Scarlet","Tender","Upper","Violet","Wandering","Amber","Bitter","Cosmic","Dusty","Endless","Fragile","Gilded","Heavy","Ivory",
    "Jagged","Lazy","Mellow","Northern","Open","Patient"};
static const char *NOUN[] = {"Echo","Harbor","Lantern","River","Compass","Garden","Signal","Orchard","Mirror","Engine","Horizon","Window",
    "Canyon","Satellite","Whisper","Bridge","Cathedral","Desert","Ember","Forest","Gravity","Highway","Island","Journey","Kingdom","Letter",
    "Meadow","Number","Ocean","Pattern","Quarry","Rhythm","Shadow","Thunder","Umbrella","Valley","Weather","Anchor","Balcony","Circuit",
    "Dragon","Elevator","Feather","Glacier","Harvest","Ink","Jungle","Kite"};
static const char *FIRST[] = {"Nora","Ivan","Lena","Omar","Maya","Theo","Sara","Kian","Elif","Hugo","Zara","Leon","Mina","Arash","Nika",
    "Felix","Yara","Dario","Anya","Pavel","Rosa","Samir","Tara","Viktor","Alma","Bruno","Clara","Dmitri","Esme","Farid","Greta","Hana"};
static const char *LAST[] = {"Vance","Moreau","Hartmann","Kowalski","Rahimi","Lindqvist","Okafor","Bellini","Novak","Tanaka","Marlowe",
    "Santos","Duarte","Keller","Yilmaz","Petrov","Alvarez","Brandt","Costa","Dahl","Ehlers","Fontaine","Grau","Holm","Ivanov","Jansen",
    "Karimi","Lorenz","Mertens","Nilsson","Ortega","Pohl"};

static int noise(Rng *r, int amp) { return (int)rng_below(r, amp + 1) + (int)rng_below(r, amp + 1) - amp; }   /* triangular */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void perm(uint16_t *p, int n, Rng *r) {
    for (int i = 0; i < n; i++) p[i] = (uint16_t)i;
    for (int i = n - 1; i > 0; i--) { int j = (int)rng_below(r, i + 1); uint16_t t = p[i]; p[i] = p[j]; p[j] = t; }
}

static void make_title(char *out, size_t cap, Rng *r) {
    const char *a = ADJ[rng_below(r, N(ADJ))], *n1 = NOUN[rng_below(r, N(NOUN))], *n2 = NOUN[rng_below(r, N(NOUN))];
    switch (rng_below(r, 5)) {
    case 0:  snprintf(out, cap, "%s %s", a, n1); break;
    case 1:  snprintf(out, cap, "The %s", n1); break;
    case 2:  snprintf(out, cap, "%s of %s", n1, n2); break;
    case 3:  snprintf(out, cap, "No %s", n1); break;
    default: snprintf(out, cap, "%s & %s", n1, n2); break;
    }
}

Track *dataset_generate(uint32_t seed, int target, int *n_out) {
    Rng r; rng_seed(&r, seed);
    Track *tr = calloc((size_t)target + 1, sizeof *tr);
    uint16_t *solo = malloc(sizeof(uint16_t) * N(FIRST) * N(LAST)), *band = malloc(sizeof(uint16_t) * N(ADJ) * N(NOUN));
    if (!tr || !solo || !band) abort();
    perm(solo, N(FIRST) * N(LAST), &r);
    perm(band, N(ADJ) * N(NOUN), &r);
    int n = 0, ns = 0, nb = 0;

    while (n < target) {
        char artist[40];
        if (rng_below(&r, 2) && ns < N(FIRST) * N(LAST)) { int k = solo[ns++]; snprintf(artist, sizeof artist, "%s %s", FIRST[k % N(FIRST)], LAST[k / N(FIRST)]); }
        else { int k = band[nb++ % (N(ADJ) * N(NOUN))]; snprintf(artist, sizeof artist, "The %s %ss", ADJ[k % N(ADJ)], NOUN[k / N(ADJ)]); }
        int g = (int)rng_below(&r, GENRE_COUNT);
        int a_bpm = G_BPM[g] + noise(&r, 14), a_en = G_EN[g] + noise(&r, 14);

        int albums = 2 + (int)rng_below(&r, 3);
        char seen_alb[4][48];
        for (int al = 0; al < albums && n < target; al++) {
            char album[48]; int tries = 0, dup;
            do {
                /* one RNG call per statement: C does not define the order of function arguments,
                 * and the catalogue must be identical on every compiler */
                int form = (int)rng_below(&r, 2);
                const char *w1 = ADJ[rng_below(&r, N(ADJ))];
                const char *w2 = NOUN[rng_below(&r, N(NOUN))];
                if (form) snprintf(album, sizeof album, "%s %s", w1, w2);
                else      snprintf(album, sizeof album, "The %s Sessions", w2);
                dup = 0; for (int k = 0; k < al; k++) if (!strcmp(seen_alb[k], album)) dup = 1;
            } while (dup && ++tries < 20);
            snprintf(seen_alb[al], sizeof seen_alb[al], "%s", album);
            int ab = noise(&r, 6), ae = noise(&r, 6);
            int tracks = 6 + (int)rng_below(&r, 5);
            char seen_t[10][48];
            for (int t = 0; t < tracks && n < target; t++) {
                Track *x = &tr[n];
                char title[48]; tries = 0;
                do {
                    make_title(title, sizeof title, &r);
                    dup = 0; for (int k = 0; k < t; k++) if (!strcmp(seen_t[k], title)) dup = 1;
                } while (dup && ++tries < 20);
                snprintf(seen_t[t], sizeof seen_t[t], "%s", title);
                uint32_t id = ((uint32_t)(n + 1) * 2654435761u) ^ (0x5bd1e995u + seed * 0x9e3779b9u);   /* bijection => unique */
                if (!id) id = 0xdeadbeefu;
                x->id = id;
                snprintf(x->title, sizeof x->title, "%s", title);
                snprintf(x->artist, sizeof x->artist, "%s", artist);
                snprintf(x->album, sizeof x->album, "%s", album);
                x->track_no = t + 1;
                x->duration_s = 120 + (int)rng_below(&r, 211);
                x->genre = g;
                x->bpm = clampi(a_bpm + ab + noise(&r, 12), 56, 190);
                x->energy = clampi(a_en + ae + noise(&r, 14), 2, 98);
                double u = rng_below(&r, 1000) / 1000.0;
                x->plays = (int)(600.0 * u * u * u * u * u * u) + (int)rng_below(&r, 4);   /* heavy-tailed: a few hits */
                n++;
            }
        }
    }
    free(solo); free(band);
    *n_out = n;
    return tr;
}
