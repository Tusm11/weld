#ifndef WELD_OVERLAY_H
#define WELD_OVERLAY_H

#include <windows.h>
#include "../core/stack.h"

int  overlay_init(HINSTANCE hInst);
void overlay_shutdown(void);

/* Open the picker over the current stack contents.  Returns 0 if the
 * overlay was shown, non-zero if it refused (empty stack, etc.). */
int  overlay_open(Stack *src);

/* True while the picker window has focus / is visible. */
int  overlay_is_open(void);

/* The main window loop calls this after the overlay closes with Enter;
 * writes the selected items (merged) to the clipboard.  Caller handles
 * stack reset + mode exit. */
int  overlay_take_result(WCHAR **out_text, size_t *out_len);
void overlay_handle_key(unsigned int vk);

#endif
