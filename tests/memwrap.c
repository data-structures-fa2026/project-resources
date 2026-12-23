#include <stdlib.h>
#include "memcheck.h"
void *__real_malloc(size_t); void *__real_calloc(size_t, size_t); void *__real_realloc(void *, size_t); void __real_free(void *);
static long live, allocs, counter, fail_at;
static int should_fail(void) { allocs++; return fail_at && ++counter == fail_at; }
void *__wrap_malloc(size_t n)            { if (should_fail()) return NULL; void *p = __real_malloc(n); if (p) live++; return p; }
void *__wrap_calloc(size_t a, size_t b)  { if (should_fail()) return NULL; void *p = __real_calloc(a, b); if (p) live++; return p; }
void *__wrap_realloc(void *p, size_t n)  { if (should_fail()) return NULL; void *q = __real_realloc(p, n); if (q && !p) live++; return q; }
void  __wrap_free(void *p)               { if (p) live--; __real_free(p); }
long mem_live(void) { return live; }
long mem_allocs(void) { return allocs; }
void mem_reset(void) { allocs = counter = 0; }
void mem_fail_at(long k) { fail_at = k; counter = 0; }
