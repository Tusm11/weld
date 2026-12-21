#ifndef WELD_TOAST_H
#define WELD_TOAST_H

#include <windows.h>

/* Show a transient toast in the bottom-right of the primary monitor.
 * Auto-dismisses after TOAST_LIFE_MS.  Calling again replaces the
 * current toast - there is only one at a time. */
void toast_show(const WCHAR *text);

/* Must be called once at startup, before any toast_show. */
int  toast_init(HINSTANCE hInst);

/* Called at shutdown. */
void toast_shutdown(void);

#endif
