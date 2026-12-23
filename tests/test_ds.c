/* Tests for your data structures. Each one gets two stages:
 *   behaviour   - does it do what ds.h says?
 *   leaks / oom - no leaked block after a normal run, and no crash / leak when the k-th malloc fails, for every k. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "ds.h"
#ifdef HAVE_WRAP
#include "memcheck.h"
#endif
#define P(i) ((void *)(uintptr_t)(i))
#define V(p) ((uintptr_t)(p))

#ifdef T_vec
static void t_vec(void) {
    Vec *v = vec_new(); assert(v && vec_len(v) == 0 && vec_pop(v) == NULL && vec_get(v, 0) == NULL);
    for (size_t i = 0; i < 1000; i++) assert(vec_push(v, P(i + 1)) == 0);
    assert(vec_len(v) == 1000 && V(vec_get(v, 999)) == 1000 && vec_get(v, 1000) == NULL);
    assert(vec_insert(v, 0, P(77)) == 0 && V(vec_get(v, 0)) == 77 && V(vec_get(v, 1)) == 1 && vec_len(v) == 1001);
    assert(vec_insert(v, vec_len(v), P(88)) == 0 && V(vec_pop(v)) == 88);
    assert(V(vec_remove(v, 0)) == 77 && V(vec_get(v, 0)) == 1 && vec_len(v) == 1000);
    assert(vec_remove(v, 5000) == NULL && vec_insert(v, 5000, P(1)) == -1 && vec_set(v, 5000, P(1)) == -1);
    assert(vec_set(v, 3, P(42)) == 0 && V(vec_get(v, 3)) == 42);
    vec_clear(v); assert(vec_len(v) == 0 && vec_push(v, P(5)) == 0 && V(vec_get(v, 0)) == 5);
    vec_free(v); vec_free(NULL);
}
static void s_vec(void) {
    Vec *v = vec_new(); if (!v) return;
    for (int i = 0; i < 40; i++) if (vec_push(v, P(i + 1))) break;
    vec_insert(v, 0, P(7)); vec_remove(v, 1); vec_pop(v); vec_clear(v); vec_push(v, P(1));
    vec_free(v);
}
#endif
#ifdef T_stack
static void t_stack(void) {
    Stack *s = stack_new(); assert(s && stack_pop(s) == NULL && stack_peek(s) == NULL);
    for (size_t i = 1; i <= 500; i++) assert(stack_push(s, P(i)) == 0);
    assert(stack_len(s) == 500 && V(stack_peek(s)) == 500);
    for (size_t i = 500; i >= 1; i--) assert(V(stack_pop(s)) == i);
    assert(stack_len(s) == 0); stack_free(s); stack_free(NULL);
}
static void s_stack(void) { Stack *s = stack_new(); if (!s) return; for (int i = 0; i < 40; i++) if (stack_push(s, P(i + 1))) break; stack_pop(s); stack_free(s); }
#endif
#ifdef T_deque
static void t_deque(void) {                       /* compare with a trivially-correct (slow) array model */
    Deque *d = dq_new(); assert(d && dq_pop_front(d) == NULL && dq_pop_back(d) == NULL);
    uintptr_t m[3000]; size_t len = 0; Rng r; rng_seed(&r, 3);
    for (int step = 0; step < 20000; step++) {
        uintptr_t x = rng_below(&r, 1000000) + 1; size_t i;
        switch (rng_below(&r, 6)) {
        case 0: if (len < 1500) { assert(dq_push_back(d, P(x)) == 0); m[len++] = x; } break;
        case 1: if (len < 1500) { assert(dq_push_front(d, P(x)) == 0); memmove(m + 1, m, len * sizeof *m); m[0] = x; len++; } break;
        case 2: if (len) { assert(V(dq_pop_front(d)) == m[0]); memmove(m, m + 1, --len * sizeof *m); } break;
        case 3: if (len) { assert(V(dq_pop_back(d)) == m[len - 1]); len--; } break;
        case 4: if (len < 1500) { i = rng_below(&r, (uint32_t)len + 1); assert(dq_insert(d, i, P(x)) == 0); memmove(m + i + 1, m + i, (len - i) * sizeof *m); m[i] = x; len++; } break;
        case 5: if (len) { i = rng_below(&r, (uint32_t)len); assert(V(dq_remove(d, i)) == m[i]); memmove(m + i, m + i + 1, (len - i - 1) * sizeof *m); len--; } break;
        }
        assert(dq_len(d) == len);
    }
    for (size_t i = 0; i < len; i++) assert(V(dq_get(d, i)) == m[i]);
    assert(dq_get(d, len) == NULL && dq_set(d, len, P(1)) == -1);
    dq_clear(d); assert(dq_len(d) == 0); dq_free(d); dq_free(NULL);
}
static void s_deque(void) {
    Deque *d = dq_new(); if (!d) return;
    for (int i = 0; i < 30; i++) { if (dq_push_back(d, P(i + 1))) break; if (dq_push_front(d, P(i + 100))) break; }
    dq_pop_front(d); dq_pop_back(d); dq_insert(d, 3, P(9)); dq_remove(d, 2);
    dq_free(d);
}
#endif
#ifdef T_dlist
static void t_dlist(void) {
    DList *l = dl_new(); assert(l && dl_len(l) == 0 && dl_first(l) == NULL);
    DNode *n[5]; for (int i = 0; i < 5; i++) { n[i] = dl_push_back(l, P(i)); assert(n[i] && dl_item(n[i]) == P(i)); }
    assert(dl_len(l) == 5 && dl_find(l, P(3)) == n[3] && dl_find(l, P(99)) == NULL);
    assert(!dl_move_up(l, n[0]) && !dl_move_down(l, n[4]));
    assert(dl_move_up(l, n[3]));                                       /* 0 1 3 2 4 */
    assert(dl_move_down(l, n[0]));                                     /* 1 0 3 2 4 */
    uintptr_t want[] = {1, 0, 3, 2, 4}; int i = 0;
    for (DNode *p = dl_first(l); p; p = dl_next(l, p)) assert(V(dl_item(p)) == want[i++]);
    assert(i == 5);
    dl_remove(l, n[3]); assert(dl_len(l) == 4 && dl_find(l, P(3)) == NULL);
    dl_remove(l, n[1]); assert(V(dl_item(dl_first(l))) == 0);
    dl_free(l); dl_free(NULL);
}
static void s_dlist(void) {
    DList *l = dl_new(); if (!l) return;
    DNode *n[10]; int k = 0;
    for (int i = 0; i < 10; i++) { n[k] = dl_push_back(l, P(i)); if (!n[k]) break; k++; }
    for (int i = 0; i < k; i++) { dl_move_up(l, n[i]); dl_move_down(l, n[i]); }
    for (int i = 0; i < k; i += 2) dl_remove(l, n[i]);
    dl_free(l);                                        /* must free the remaining nodes itself */
}
#endif
#ifdef T_hash
static void t_hash(void) {
    Hash *h = hash_new(); assert(h && hash_len(h) == 0);
    for (uint32_t i = 1; i <= 50000; i++) assert(hash_put(h, i * 2654435761u, P(i)) == 0);
    assert(hash_len(h) == 50000);
    for (uint32_t i = 1; i <= 50000; i++) { void *v = NULL; assert(hash_get(h, i * 2654435761u, &v) == 1 && V(v) == i); }
    assert(hash_get(h, 12345, NULL) == 0 && hash_put(h, 2654435761u, P(9)) == 1 && hash_len(h) == 50000);
    for (uint32_t i = 1; i <= 50000; i += 2) assert(hash_del(h, i * 2654435761u) == 1);
    assert(hash_len(h) == 25000 && hash_get(h, 2654435761u, NULL) == 0 && hash_get(h, 2u * 2654435761u, NULL) == 1 && hash_del(h, 2654435761u) == 0);
    hash_clear(h); assert(hash_len(h) == 0 && hash_put(h, 5, P(5)) == 0 && hash_get(h, 5, NULL) == 1);
    hash_free(h); hash_free(NULL);
}
static void s_hash(void) {
    Hash *h = hash_new(); if (!h) return;
    for (uint32_t i = 0; i < 200; i++) if (hash_put(h, i * 7919u, P(i)) < 0) break;
    for (uint32_t i = 0; i < 200; i += 2) hash_del(h, i * 7919u);
    hash_clear(h); hash_put(h, 1, P(1));
    hash_free(h);
}
#endif
#ifdef T_sort
typedef struct { int key, seq; } Item;
static int cmp_item(const void *a, const void *b) { return ((const Item *)a)->key - ((const Item *)b)->key; }
static void t_sort(void) {
    enum { N = 5000 }; static Item it[N]; static void *p[N]; Rng r; rng_seed(&r, 1);
    for (int i = 0; i < N; i++) { it[i].key = (int)rng_below(&r, 20); it[i].seq = i; p[i] = &it[i]; }
    assert(merge_sort(p, N, cmp_item) == 0 && merge_sort(p, 0, cmp_item) == 0 && merge_sort(p, 1, cmp_item) == 0);
    for (int i = 1; i < N; i++) { const Item *a = p[i - 1], *b = p[i]; assert(a->key < b->key || (a->key == b->key && a->seq < b->seq)); }   /* sorted AND stable */
    int count[27] = {0}; Rng r2; rng_seed(&r2, 42);                 /* all 6 orders of 3 items ~equally often */
    for (int t = 0; t < 60000; t++) { void *a[3] = {P(0), P(1), P(2)}; shuffle(a, 3, &r2); count[V(a[0]) * 9 + V(a[1]) * 3 + V(a[2])]++; }
    int seen = 0; for (int i = 0; i < 27; i++) if (count[i]) { seen++; assert(count[i] > 9400 && count[i] < 10600); }
    assert(seen == 6);
}
static void s_sort(void) {
    static Item it[64]; void *p[64]; Rng r; rng_seed(&r, 5);
    for (int i = 0; i < 64; i++) { it[i].key = (int)rng_below(&r, 10); it[i].seq = i; p[i] = &it[i]; }
    void *copy[64]; memcpy(copy, p, sizeof p);
    if (merge_sort(p, 64, cmp_item) != 0 && memcmp(copy, p, sizeof p)) abort();   /* on failure the array must be untouched */
    shuffle(p, 64, &r);
}
#endif

static int stage(int (*fn)(void)) {
    fflush(stdout); pid_t pid = fork();
    if (pid == 0) _exit(fn());
    int st; waitpid(pid, &st, 0);
    if (WIFSIGNALED(st)) return -WTERMSIG(st);
    return WEXITSTATUS(st);
}
#ifdef HAVE_WRAP
static int leak_oom(void (*sc)(void)) {
    mem_fail_at(0); long base = mem_live(); mem_reset(); sc();
    if (mem_live() != base) return 1;                                   /* leak in a normal run */
    long total = mem_allocs();
    for (long k = 1; k <= total; k++) { mem_fail_at(k); sc(); mem_fail_at(0); if (mem_live() != base) return 2; }
    return 0;                                                           /* (a crash shows up as a signal) */
}
#endif
static const char *why(int rc) {
    static char b[48];
    if (rc == 0) return "ok";
    if (rc == 1) return "FAIL: memory leaked after a normal run";
    if (rc == 2) return "FAIL: memory leaked when malloc failed";
    if (rc < 0) { snprintf(b, sizeof b, "CRASH (signal %d: failed assert or bad memory access)", -rc); return b; }
    return "FAIL";
}
#define DEF(S) static int b_##S(void) { t_##S(); return 0; }
#ifdef HAVE_WRAP
#define DEF2(S) static int l_##S(void) { return leak_oom(s_##S); }
#else
#define DEF2(S)
#endif
#define RUN(S) do { int b = stage(b_##S); printf("  %-6s behaviour: %-3s", #S, b == 0 ? "ok" : "NO"); if (b) printf("  <- %s", why(b)); \
    if (!b && have_wrap) { int l = stage(l_##S); printf("   leaks+oom: %s", l == 0 ? "ok" : why(l)); bad += l != 0; } \
    printf("\n"); bad += b != 0; any++; } while (0)
#ifdef T_vec
DEF(vec) DEF2(vec)
#endif
#ifdef T_stack
DEF(stack) DEF2(stack)
#endif
#ifdef T_deque
DEF(deque) DEF2(deque)
#endif
#ifdef T_dlist
DEF(dlist) DEF2(dlist)
#endif
#ifdef T_hash
DEF(hash) DEF2(hash)
#endif
#ifdef T_sort
DEF(sort) DEF2(sort)
#endif

int main(void) {
    int bad = 0, any = 0;
#ifdef HAVE_WRAP
    int have_wrap = 1;
#else
    int have_wrap = 0;
    puts("(sanitizer build: leaks are reported by AddressSanitizer at exit; malloc-failure injection is skipped)");
#endif
    puts("data structures:");
#ifdef T_vec
    RUN(vec);
#endif
#ifdef T_stack
    RUN(stack);
#endif
#ifdef T_deque
    RUN(deque);
#endif
#ifdef T_dlist
    RUN(dlist);
#endif
#ifdef T_hash
    RUN(hash);
#endif
#ifdef T_sort
    RUN(sort);
#endif
    if (!any) puts("  nothing yet: create ds/vec.c, ds/stack.c, ds/deque.c, ds/dlist.c, ds/hash.c, ds/sort.c");
    (void)have_wrap;
    return bad ? 1 : 0;
}
