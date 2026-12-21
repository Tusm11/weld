#ifndef WELD_CLIPBOARD_H
#define WELD_CLIPBOARD_H

#include <windows.h>

/* Read the current clipboard as UTF-16 plain text.
 * On success returns a newly-allocated null-terminated WCHAR string the
 * caller must free() and writes its length (in WCHARs, not bytes) to
 * *out_len.  On failure returns NULL. */
WCHAR *clipboard_read_text(size_t *out_len);

#endif

/* Write `text` (null-terminated, `len` WCHARs) to the clipboard as
 * CF_UNICODETEXT.  Returns 0 on success, non-zero on failure. */
int clipboard_write_text(const WCHAR *text, size_t len);
