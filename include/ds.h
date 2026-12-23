/* ds.h — THE CONTRACT of the six core data structures. (Given.)
 *
 * You write the structs and the functions, one file per structure: ds/vec.c, ds/stack.c, ds/deque.c,
 * ds/dlist.c, ds/hash.c, ds/sort.c.  The types are opaque: this header says WHAT each function does, never HOW.
 *
 * Common rules (they are tested):
 *   - Items are `void *`.  Small numbers travel as (void *)(uintptr_t)n.  A container does NOT own its items:
 *     xxx_free() frees the container itself and never the things you stored.
 *   - xxx_new() returns NULL if out of memory.  xxx_free(NULL) is allowed and does nothing.
 *   - Functions that can run out of memory return -1 (or NULL) and leave the structure valid and unchanged.
 *   - Out-of-range index / empty container: return NULL (or -1), never crash. */
#ifndef DS_H
#define DS_H
#include <stddef.h>
#include <stdint.h>
#include "nava.h"            /* Rng */

/* ---- ds/vec.c : dynamic array ---- */
typedef struct Vec Vec;
Vec   *vec_new(void);
void   vec_free(Vec *v);
size_t vec_len(const Vec *v);
int    vec_push(Vec *v, void *item);                 /* 0 ok, -1 out of memory. Amortised O(1) */
void  *vec_pop(Vec *v);                              /* NULL if empty */
void  *vec_get(const Vec *v, size_t i);              /* NULL if i >= len */
int    vec_set(Vec *v, size_t i, void *item);        /* 0 ok, -1 if i >= len */
int    vec_insert(Vec *v, size_t i, void *item);     /* 0 <= i <= len; shifts the tail right. -1 on error */
void  *vec_remove(Vec *v, size_t i);                 /* shifts the tail left; NULL if i >= len */
void   vec_clear(Vec *v);                            /* len = 0, keeps the memory */

/* ---- ds/stack.c : LIFO ---- */
typedef struct Stack Stack;
Stack *stack_new(void);
void   stack_free(Stack *s);
size_t stack_len(const Stack *s);
int    stack_push(Stack *s, void *item);
void  *stack_pop(Stack *s);                          /* NULL if empty */
void  *stack_peek(const Stack *s);                   /* NULL if empty */

/* ---- ds/deque.c : double-ended queue (circular array) ---- */
typedef struct Deque Deque;
Deque *dq_new(void);
void   dq_free(Deque *d);
size_t dq_len(const Deque *d);
int    dq_push_back(Deque *d, void *item);
int    dq_push_front(Deque *d, void *item);
void  *dq_pop_front(Deque *d);                       /* NULL if empty */
void  *dq_pop_back(Deque *d);
void  *dq_get(const Deque *d, size_t i);             /* i-th from the front; NULL if out of range */
int    dq_set(Deque *d, size_t i, void *item);
int    dq_insert(Deque *d, size_t i, void *item);    /* O(n) is fine */
void  *dq_remove(Deque *d, size_t i);                /* O(n) is fine */
void   dq_clear(Deque *d);

/* ---- ds/dlist.c : doubly linked list with node handles ---- */
typedef struct DList DList;
typedef struct DNode DNode;
DList *dl_new(void);
void   dl_free(DList *l);                            /* frees every node, not the items */
size_t dl_len(const DList *l);
DNode *dl_push_back(DList *l, void *item);           /* handle of the new node, NULL if out of memory */
void   dl_remove(DList *l, DNode *n);                /* O(1): frees the node, not the item */
DNode *dl_first(const DList *l);
DNode *dl_next(const DList *l, DNode *n);            /* NULL after the last node */
void  *dl_item(const DNode *n);
DNode *dl_find(const DList *l, void *item);          /* O(n); NULL if absent */
int    dl_move_up(DList *l, DNode *n);               /* swap with the previous node by re-linking; 0 if already first */
int    dl_move_down(DList *l, DNode *n);             /* 0 if already last */

/* ---- ds/hash.c : hash table, uint32 key -> pointer ---- */
typedef struct Hash Hash;
Hash  *hash_new(void);
void   hash_free(Hash *h);
size_t hash_len(const Hash *h);
int    hash_put(Hash *h, uint32_t key, void *val);   /* 0 = inserted, 1 = replaced, -1 = out of memory */
int    hash_get(const Hash *h, uint32_t key, void **val);   /* 1 = found (val may be NULL), 0 = not found */
int    hash_del(Hash *h, uint32_t key);              /* 1 = it was there */
void   hash_clear(Hash *h);                          /* removes every entry, keeps the table usable */

/* ---- ds/sort.c ---- */
int    merge_sort(void **a, size_t n, int (*cmp)(const void *, const void *));   /* STABLE, O(n log n). -1 on OOM: array untouched */
void   shuffle(void **a, size_t n, Rng *rng);        /* Fisher-Yates; every permutation equally likely */

#endif
