/*
 * hook.c - low-level keyboard hook for weld.
 *
 * Fires on every keydown system-wide; callback runs on the input
 * thread, so it stays tiny: check modifiers, PostMessageW, return.
 */

#include "hook.h"

static HHOOK g_hook           = NULL;
static HWND  g_target         = NULL;
static int   g_overlay_active = 0;

static LRESULT CALLBACK ll_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN)) {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lp;

        int ctrl  = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        int shift = (GetAsyncKeyState(VK_SHIFT)   & 0x8000) != 0;
        int alt   = (GetAsyncKeyState(VK_MENU)    & 0x8000) != 0;

        if (g_target) {
            if (ctrl && !shift && !alt && k->vkCode == 'C') {
                PostMessageW(g_target, WM_WELD_CTRL_C, 0, 0);
            } else if (ctrl && !shift && !alt && k->vkCode == 'V') {
                PostMessageW(g_target, WM_WELD_CTRL_V, 0, 0);
            } else if (!ctrl && !shift && !alt && k->vkCode == VK_ESCAPE) {
                PostMessageW(g_target, WM_WELD_ESC, 0, 0);
            } else if (ctrl && !shift && !alt && k->vkCode == VK_SPACE) {
                PostMessageW(g_target, WM_WELD_OVERLAY, 0, 0);
            }
        }
    }
    return CallNextHookEx(g_hook, code, wp, lp);
}

int hook_install(HWND target)
{
    if (g_hook) return 0;
    g_target = target;
    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, ll_proc,
                               GetModuleHandleW(NULL), 0);
    if (!g_hook) { g_target = NULL; return 1; }
    return 0;
}

void hook_set_overlay_active(int active)
{
    g_overlay_active = active;
}

void hook_remove(void)
{
    if (g_hook) {
        UnhookWindowsHookEx(g_hook);
        g_hook   = NULL;
        g_target = NULL;
    }
}
