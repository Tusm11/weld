#include "stack.h" /* Stack, STACK_MAX_ITEMS, STACK_MAX_ITEM_CHARS */ /*used to define the stack data structure and its maximum values */
#include <stdlib.h>
#include <string.h>

void stack_init(Stack *s) /*initializes the stack */
{
    memset(s, 0, sizeof(*s));
}

void stack_clear(Stack *s) /*function used to clear the stack and free any allocated memory for the items in the stack*/
{
    size_t i;
    for (i = 0; i < s->count; i++) {
        free(s->items[i]);
        s->items[i]= NULL;
        s->lens [i]= 0;
    }
    s->count = 0;
}

int stack_push(Stack *s, const WCHAR *text)/*function used to push a new item onto the stack*/
{
    size_t  len; /*length of the text to be pushed*/
    WCHAR  *copy;/*copy of the text to be pushed*/

    if (!text) return 1;

    len = wcslen(text);
    if (len == 0 || len > STACK_MAX_ITEM_CHARS) return 1;

    copy = (WCHAR *)malloc((len + 1) * sizeof(WCHAR));
    if (!copy) return 1;
    memcpy(copy, text, (len + 1) * sizeof(WCHAR));

    /* If full, drop the oldest (shift left). */
    if (s->count == STACK_MAX_ITEMS) {
        size_t i;
        free(s->items[0]);
        for (i = 1; i < STACK_MAX_ITEMS; i++) {
            s->items[i - 1] = s->items[i];
            s->lens [i - 1] = s->lens [i];
        }
        s->count--;
    }

    s->items[s->count] = copy;
    s->lens [s->count] = len;
    s->count++;
    return 0;
}

size_t stack_count(const Stack *s)
{
    return s->count;
}

WCHAR *stack_merge(const Stack *s, const WCHAR *sep, size_t *out_len) /*function used to merge the items in the stack into a single string*/
{
    size_t  sep_len, total, i, pos;
    WCHAR  *buf;

    if (out_len) *out_len = 0;
    if (s->count == 0) return NULL;
    if (!sep) sep = L"";
    sep_len = wcslen(sep);

    /* Compute total length: sum(item lens) + sep_len * (count - 1). */
    total = 0;
    for (i = 0; i < s->count; i++) total += s->lens[i];
    if (s->count > 1) total += sep_len * (s->count - 1);

    buf = (WCHAR *)malloc((total + 1) * sizeof(WCHAR));
    if (!buf) return NULL;

    pos = 0;
    for (i = 0; i < s->count; i++) {
        memcpy(buf + pos, s->items[i], s->lens[i] * sizeof(WCHAR));
        pos += s->lens[i];
        if (i + 1 < s->count && sep_len > 0) {
            memcpy(buf + pos, sep, sep_len * sizeof(WCHAR));
            pos += sep_len;
        }
    }
    buf[pos] = L'\0';

    if (out_len) *out_len = total;
    return buf;
}
