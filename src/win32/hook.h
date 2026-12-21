#ifndef WELD_HOOK_H
#define WELD_HOOK_H

#include <windows.h>

/* Messages posted by the low-level keyboard hook to the main window.
 * The hook callback does only this post + CallNextHookEx so no real
 * work runs on the input thread. */
#define WM_WELD_CTRL_C      (WM_APP + 2)  /* Ctrl+C, no other modifiers */
#define WM_WELD_CTRL_V      (WM_APP + 3)  /* Ctrl+V, no other modifiers */
#define WM_WELD_ESC         (WM_APP + 5)  /* Escape, no modifiers */
#define WM_WELD_OVERLAY     (WM_APP + 6)  /* Ctrl+Space */
#define WM_WELD_OVERLAY_KEY (WM_APP + 7)  /* vk routed while overlay open */

int  hook_install(HWND target);
void hook_set_overlay_active(int active);
void hook_remove(void);

#endif
