/*
 * clipboard.c - read plain text from the Windows clipboard.
 *
 * The clipboard is a shared resource; another process may hold it
 * briefly.  OpenClipboard can fail transiently, so we retry a few
 * times with a short sleep.
 */

#include "clipboard.h"
#include <stdlib.h>
#include <string.h>

#define OPEN_RETRIES 10
#define OPEN_DELAY_MS 10

WCHAR *clipboard_read_text(size_t *out_len)
{
    HANDLE   h;
    WCHAR   *src;
    WCHAR   *copy;
    size_t   len;
    int      i;

    if (out_len) *out_len = 0;

    for (i = 0; i < OPEN_RETRIES; i++) {
        if (OpenClipboard(NULL)) break;
        Sleep(OPEN_DELAY_MS);
    }
    if (i == OPEN_RETRIES) return NULL;

    h = GetClipboardData(CF_UNICODETEXT);
    if (!h) { CloseClipboard(); return NULL; }

    src = (WCHAR *)GlobalLock(h);
    if (!src) { CloseClipboard(); return NULL; }

    len = wcslen(src);
    copy = (WCHAR *)malloc((len + 1) * sizeof(WCHAR));
    if (copy) memcpy(copy, src, (len + 1) * sizeof(WCHAR));

    GlobalUnlock(h);
    CloseClipboard();

    if (!copy) return NULL;
    if (out_len) *out_len = len;
    return copy;
}

int clipboard_write_text(const WCHAR *text, size_t len)
{
    HGLOBAL  h;
    WCHAR   *dst;
    int      i;

    if (!text) return 1;

    h = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(WCHAR));
    if (!h) return 1;

    dst = (WCHAR *)GlobalLock(h);
    if (!dst) { GlobalFree(h); return 1; }
    memcpy(dst, text, len * sizeof(WCHAR));
    dst[len] = L'\0';
    GlobalUnlock(h);

    for (i = 0; i < OPEN_RETRIES; i++) {
        if (OpenClipboard(NULL)) break;
        Sleep(OPEN_DELAY_MS);
    }
    if (i == OPEN_RETRIES) { GlobalFree(h); return 1; }

    if (!EmptyClipboard()) { CloseClipboard(); GlobalFree(h); return 1; }

    /* Once SetClipboardData succeeds, the system owns the HGLOBAL. */
    if (!SetClipboardData(CF_UNICODETEXT, h)) {
        CloseClipboard();
        GlobalFree(h);
        return 1;
    }

    CloseClipboard();
    return 0;
}
