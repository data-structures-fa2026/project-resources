#ifndef MEMCHECK_H
#define MEMCHECK_H
/* malloc/free counters (linked in with -Wl,--wrap). Used by the leak and out-of-memory tests. */
long mem_live(void);          /* blocks allocated and not yet freed */
long mem_allocs(void);        /* allocation calls since mem_reset() */
void mem_reset(void);
void mem_fail_at(long k);     /* make the k-th allocation from now fail (return NULL); 0 = never */
#endif
