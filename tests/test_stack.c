/*
 * Unit tests for core/stack.c.
 * No Win32 required at runtime; stack.c uses only WCHAR which the
 * standard C runtime resolves via <windows.h> including <wchar.h>
 * types.  Compiled with /DWIN32_LEAN_AND_MEAN like the main build.
 */

#include "../src/core/stack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int fails = 0;

#define CHECK(cond, name) do { \
    if (!(cond)) { wprintf(L"FAIL: %hs\n", name); fails++; } \
    else         { wprintf(L"ok:   %hs\n", name); } \
} while (0)

static void test_init_empty(void)
{
    Stack s;
    stack_init(&s);
    CHECK(stack_count(&s) == 0, "init: count=0");
}

static void test_push_single(void)
{
    Stack s;
    stack_init(&s);
    CHECK(stack_push(&s, L"hello") == 0, "push: returns 0");
    CHECK(stack_count(&s) == 1,          "push: count=1");
    CHECK(s.lens[0] == 5,                "push: len=5");
    CHECK(wcscmp(s.items[0], L"hello") == 0, "push: content matches");
    stack_clear(&s);
}

static void test_push_rejects_empty(void)
{
    Stack s;
    stack_init(&s);
    CHECK(stack_push(&s, L"") != 0,      "push empty: refused");
    CHECK(stack_push(&s, NULL) != 0,     "push NULL: refused");
    CHECK(stack_count(&s) == 0,          "push rejects: count still 0");
}

static void test_overflow_drops_oldest(void)
{
    Stack s;
    int   i;
    WCHAR buf[8];
    stack_init(&s);
    for (i = 0; i < STACK_MAX_ITEMS + 2; i++) {
        _snwprintf_s(buf, 8, _TRUNCATE, L"n%d", i);
        stack_push(&s, buf);
    }
    CHECK(stack_count(&s) == STACK_MAX_ITEMS,
          "overflow: count capped at MAX");
    /* Oldest two were dropped -> first remaining is "n2". */
    CHECK(wcscmp(s.items[0], L"n2") == 0,
          "overflow: oldest dropped, index 0 is n2");
    stack_clear(&s);
}

static void test_clear_resets(void)
{
    Stack s;
    stack_init(&s);
    stack_push(&s, L"a");
    stack_push(&s, L"b");
    stack_clear(&s);
    CHECK(stack_count(&s) == 0,          "clear: count=0");
    CHECK(s.items[0] == NULL,            "clear: items[0]=NULL");
}

static void test_merge_two(void)
{
    Stack  s;
    WCHAR *m;
    size_t len;
    stack_init(&s);
    stack_push(&s, L"ab");
    stack_push(&s, L"cd");
    m = stack_merge(&s, L"\n", &len);
    CHECK(m != NULL,                    "merge: non-null");
    CHECK(len == 5,                     "merge: len=5");
    CHECK(wcscmp(m, L"ab\ncd") == 0,    "merge: content=ab\\ncd");
    free(m);
    stack_clear(&s);
}

static void test_merge_single_no_sep(void)
{
    Stack  s;
    WCHAR *m;
    size_t len;
    stack_init(&s);
    stack_push(&s, L"only");
    m = stack_merge(&s, L"-", &len);
    CHECK(wcscmp(m, L"only") == 0,      "merge single: no separator");
    CHECK(len == 4,                     "merge single: len=4");
    free(m);
    stack_clear(&s);
}

static void test_merge_empty_returns_null(void)
{
    Stack  s;
    WCHAR *m;
    size_t len;
    stack_init(&s);
    m = stack_merge(&s, L"\n", &len);
    CHECK(m == NULL,                    "merge empty: NULL");
    CHECK(len == 0,                     "merge empty: len=0");
}

int wmain(void)
{
    test_init_empty();
    test_push_single();
    test_push_rejects_empty();
    test_overflow_drops_oldest();
    test_clear_resets();
    test_merge_two();
    test_merge_single_no_sep();
    test_merge_empty_returns_null();

    wprintf(L"\n%s (%d failures)\n",
            fails == 0 ? L"PASS" : L"FAIL", fails);
    return fails == 0 ? 0 : 1;
}
