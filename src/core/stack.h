#ifndef WELD_STACK_H
#define WELD_STACK_H

#include <stddef.h>
#include <windows.h>

#define STACK_MAX_ITEMS     9
#define STACK_MAX_ITEM_CHARS (1u << 20)  /* 1 Mi wchars per item - cap */

/* Pure-C stack of wide strings. No Win32, no allocations outside push/clear.
 * Owns the strings it holds; push copies the input.  Not thread-safe. */
typedef struct {
    WCHAR *items[STACK_MAX_ITEMS];
    size_t lens [STACK_MAX_ITEMS];  /* length in WCHARs, not bytes */
    size_t count;
} Stack;

void   stack_init (Stack *s);
void   stack_clear(Stack *s);

/* Push a copy of `text` (null-terminated).  If the stack is full, drops
 * the oldest item to make room.  Returns 0 on success, non-zero on OOM
 * or oversize input. */
int    stack_push (Stack *s, const WCHAR *text);

size_t stack_count(const Stack *s);

#endif

/* Join all items with `sep` between them.
 * Returns a newly-allocated null-terminated WCHAR string the caller
 * must free().  Writes total length (in WCHARs) to *out_len.
 * Returns NULL on OOM or empty stack. */
WCHAR *stack_merge(const Stack *s, const WCHAR *sep, size_t *out_len);
