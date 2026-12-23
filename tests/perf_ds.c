/* Scaling test: time per operation with n items, and with 8n items. A good structure barely slows down;
 * a hidden O(n) makes the ratio about 8. Relative, so your laptop's speed does not matter. */
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include "ds.h"
#define P(i) ((void *)(uintptr_t)(i))
#ifndef LIM_VEC
#define LIM_VEC 5.0
#define LIM_STACK 5.0
#define LIM_DEQUE 5.0
#define LIM_HASH 5.0
#define LIM_DLIST 5.0
#define LIM_SORT 3.0
#endif
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static void r_vec(size_t n)   { Vec *v = vec_new(); for (size_t i = 0; i < n; i++) vec_push(v, P(i)); size_t s = 0; for (size_t i = 0; i < n; i++) s += (size_t)vec_get(v, i); vec_free(v); if (s == 1) puts(""); }
static void r_stack(size_t n) { Stack *s = stack_new(); for (size_t i = 0; i < n; i++) stack_push(s, P(i)); for (size_t i = 0; i < n; i++) stack_pop(s); stack_free(s); }
static void r_deque(size_t n) { Deque *d = dq_new(); for (size_t i = 0; i < n; i++) { dq_push_back(d, P(i)); dq_push_front(d, P(i)); } for (size_t i = 0; i < n; i++) { dq_pop_front(d); dq_pop_back(d); } dq_free(d); }
static void r_hash(size_t n)  { Hash *h = hash_new(); for (size_t i = 0; i < n; i++) hash_put(h, (uint32_t)(i * 2654435761u), P(i)); for (size_t i = 0; i < n; i++) hash_get(h, (uint32_t)(i * 2654435761u), NULL); hash_free(h); }
static void r_dlist(size_t n) { DList *l = dl_new(); DNode **h = malloc(n * sizeof *h); for (size_t i = 0; i < n; i++) h[i] = dl_push_back(l, P(i)); for (size_t i = 0; i < n; i += 2) dl_move_up(l, h[i]); for (size_t i = 0; i < n; i++) dl_remove(l, h[i]); free(h); dl_free(l); }
static int cmp(const void *a, const void *b) { uintptr_t x = (uintptr_t)a, y = (uintptr_t)b; return (x > y) - (x < y); }
static void r_sort(size_t n)  { void **a = malloc(n * sizeof *a); Rng r; rng_seed(&r, 1); for (size_t i = 0; i < n; i++) a[i] = P(rng_next(&r)); merge_sort(a, n, cmp); free(a); }
static double ns_per_op(void (*f)(size_t), size_t n) { double best = 1e30; for (int k = 0; k < 5; k++) { double t = now(); f(n); t = now() - t; if (t < best) best = t; } return best * 1e9 / (double)n; }
static void too_slow(int sig) { (void)sig; const char m[] = "  TOO SLOW: this operation did not finish within 20 seconds (a hidden O(n) per item?)\n"; if (write(1, m, sizeof m - 1) < 0) { } _exit(1); }
int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0); signal(SIGALRM, too_slow);
    struct { const char *name; void (*f)(size_t); double limit; int present; } t[] = {
        { "vec    push+get", r_vec, LIM_VEC, 1 }, { "stack  push+pop", r_stack, LIM_STACK, 1 }, { "deque  push/pop both ends", r_deque, LIM_DEQUE, 1 },
        { "hash   put+get", r_hash, LIM_HASH, 1 }, { "dlist  push+move+remove(handle)", r_dlist, LIM_DLIST, 1 }, { "sort   merge_sort", r_sort, LIM_SORT, 1 } };
    const size_t n1 = 20000, n2 = 8 * n1; int bad = 0;
    printf("%-34s %9s %9s %7s %7s\n", "operation (ns per item)", "n=20k", "n=160k", "ratio", "limit");
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
        printf("%-34s ", t[i].name); alarm(20);
        double a = ns_per_op(t[i].f, n1), b = ns_per_op(t[i].f, n2), ratio = b / a;
        int ok = ratio <= t[i].limit && b < 5000;
        alarm(0);
        printf("%9.1f %9.1f %7.2f %7.1f  %s\n", a, b, ratio, t[i].limit, ok ? "ok" : "TOO SLOW (it grows faster than it should)");
        bad += !ok;
    }
    return bad ? 1 : 0;
}
