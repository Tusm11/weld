/*
 * weld - a tiny Windows clipboard tool that merges successive copies.
 * main.c: entry point, window procedure, stacking state machine.
 *
 * Shortcuts:
 *   Ctrl+C                  single press - normal copy, we don't touch it
 *   Ctrl+C, Ctrl+C          within DOUBLE_TAP_MS: enter stacking mode;
 *                           the current clipboard content becomes item 1
 *   Ctrl+C (while stacking) read clipboard, push to stack, write merged
 *                           content back so next Ctrl+V pastes the stack
 *   Ctrl+Space              open the picker overlay to paste a subset
 *   Ctrl+V                  exit stacking (system pastes merged content)
 *   Esc                     exit stacking, clear stack, no paste
 *
 * Threading: everything runs on the main thread.  The LL keyboard hook
 * callback runs on the system input thread, but it only calls
 * PostMessageW -- all real work (clipboard I/O, stack ops) happens
 * in wnd_proc so slow work can't block the OS input queue.
 */

#include <windows.h>
#include <shellscalingapi.h>
#include <stdio.h>
#include <stdlib.h>
#include "win32/tray.h"
#include "win32/hook.h"
#include "win32/clipboard.h"
#include "win32/toast.h"
#include "win32/overlay.h"
#include "win32/autostart.h"
#include "core/stack.h"

/* Max delay between the two Ctrl+Cs that arm stacking mode.
 * 400ms matches the Windows system double-click default - people
 * already know this rhythm from mouse double-clicks. */
#define DOUBLE_TAP_MS   400

/* Delay between seeing Ctrl+C and reading the clipboard.  The key
 * press reaches our hook BEFORE the source app has written to the
 * clipboard, so without this we'd read stale content. */
#define READ_DELAY_MS    30

static const WCHAR kClassName[] = L"WeldHiddenWindow";

static Stack      g_stack;
static int        g_mode_active       = 0;
static ULONGLONG  g_last_ctrl_c_tick  = 0;

/* --- debug logging ------------------------------------------------- */
/* All log output is one OutputDebugStringW call per line; DebugView
 * treats each call as a separate entry, so filtering by prefix needs
 * the whole "[weld] ..." atom in one call. */

static void dbg(const WCHAR *s)
{
    WCHAR buf[512];
    _snwprintf_s(buf, 512, _TRUNCATE, L"[weld] %s\n", s);
    OutputDebugStringW(buf);
}

static void dbg_fmt(const WCHAR *fmt, ...)
{
    WCHAR msg[256];
    WCHAR out[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, 256, _TRUNCATE, fmt, ap);
    va_end(ap);
    _snwprintf_s(out, 512, _TRUNCATE, L"[weld] %s\n", msg);
    OutputDebugStringW(out);
}

/* --- state transitions -------------------------------------------- */

static void update_tip(void)
{
    WCHAR tip[64];
    if (g_mode_active) {
        _snwprintf_s(tip, 64, _TRUNCATE,
                     L"weld - stacking (%zu)", g_stack.count);
    } else {
        _snwprintf_s(tip, 64, _TRUNCATE, L"weld (idle)");
    }
    tray_set_tip(tip);
}

static void exit_mode(const WCHAR *reason)
{
    if (!g_mode_active) return;
    g_mode_active = 0;
    stack_clear(&g_stack);
    g_last_ctrl_c_tick = 0;
    dbg_fmt(L"mode OFF (%s)", reason);
    update_tip();
}

/* Read the clipboard (blocking a few ms for retries if another
 * process holds it), push the text onto the stack, and if the stack
 * now has more than one item, merge and WRITE the merged result back
 * to the clipboard so a subsequent Ctrl+V pastes the stack. */
static void push_current_clipboard(void)
{
    WCHAR  *text;
    size_t  len;
    WCHAR   toast[64];

    Sleep(READ_DELAY_MS);

    text = clipboard_read_text(&len);
    if (!text) {
        dbg(L"stack: no text on clipboard (ignored)");
        return;
    }

    if (stack_push(&g_stack, text) != 0) {
        dbg(L"stack: push failed");
        free(text);
        return;
    }
    dbg_fmt(L"stack: push -> count=%zu, len=%zu", g_stack.count, len);
    free(text);

    if (g_stack.count > 1) {
        size_t merged_len;
        WCHAR *merged = stack_merge(&g_stack, L"\n", &merged_len);
        if (merged) {
            if (clipboard_write_text(merged, merged_len) == 0) {
                dbg_fmt(L"stack: merged %zu chars to clipboard", merged_len);
            } else {
                dbg(L"stack: merge write FAILED");
            }
            free(merged);
        }
    }

    _snwprintf_s(toast, 64, _TRUNCATE,
                 L"Stacking: %zu item%s", g_stack.count,
                 g_stack.count == 1 ? L"" : L"s");
    toast_show(toast);
    update_tip();
}

static void handle_ctrl_c(void)
{
    ULONGLONG now = GetTickCount64();

    if (g_mode_active) {
        /* Already stacking - every Ctrl+C appends, no timing gate. */
        push_current_clipboard();
        g_last_ctrl_c_tick = now;
        return;
    }

    /* Outside mode: a lone Ctrl+C is left to the OS; we only record
     * the tick so a follow-up press within DOUBLE_TAP_MS can arm
     * stacking.  The first-ever Ctrl+C has g_last_ctrl_c_tick == 0,
     * which guards against the uninitialized tick winning the window
     * comparison on the next press. */
    if (g_last_ctrl_c_tick != 0 &&
        (now - g_last_ctrl_c_tick) <= DOUBLE_TAP_MS)
    {
        dbg(L"double-tap detected -> mode ON");
        g_mode_active = 1;
        stack_clear(&g_stack);
        update_tip();
        push_current_clipboard();
    }
    g_last_ctrl_c_tick = now;
}

/* Called after the overlay closes.  The overlay itself already wrote
 * the selected subset to the clipboard (synchronously inside Enter -
 * see overlay.c for why), so we only need to notice the commit, flash
 * a confirmation, and leave stacking mode. */
static void handle_overlay_result(void)
{
    WCHAR  *text = NULL;
    size_t  len  = 0;

    if (overlay_take_result(&text, &len) == 0) {
        if (text) free(text);
        dbg(L"overlay: committed, exiting mode");
        toast_show(L"Ready to paste");
        exit_mode(L"overlay");
    }
}

/* --- window procedure --------------------------------------------- */

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg,
                                 WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_WELD_TRAY:
        if (lp == WM_RBUTTONUP) tray_show_menu(hwnd);
        return 0;

    /* Hook posts these on every matching keypress; we only act when
     * the overlay is closed so the picker's own navigation isn't
     * disturbed by its own key presses leaking back through. */
    case WM_WELD_CTRL_C:
        if (overlay_is_open()) return 0;
        handle_ctrl_c();
        return 0;

    case WM_WELD_CTRL_V:
        if (overlay_is_open()) return 0;
        if (g_mode_active) exit_mode(L"paste");
        return 0;

    case WM_WELD_ESC:
        if (overlay_is_open()) return 0;
        if (g_mode_active) exit_mode(L"esc");
        return 0;

    case WM_WELD_OVERLAY:
        if (g_mode_active && !overlay_is_open()) {
            overlay_open(&g_stack);
        }
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDM_WELD_AUTOSTART:
            if (autostart_is_enabled()) {
                autostart_disable();
                toast_show(L"Autostart OFF");
            } else {
                autostart_enable();
                toast_show(L"Autostart ON");
            }
            return 0;
        case IDM_WELD_QUIT:
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;

    case WM_DESTROY:
        hook_remove();
        overlay_shutdown();
        toast_shutdown();
        tray_remove(hwnd);
        stack_clear(&g_stack);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* --- entry point --------------------------------------------------- */

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE prev, LPWSTR cmd, int show)
{
    WNDCLASSW wc  = {0};
    HWND      hwnd;
    MSG       msg;

    (void)prev; (void)cmd; (void)show;

    /* Single-instance guard.  A named mutex in Local\ scopes it to
     * this user's session.  We never release it - Windows reclaims
     * it when the process exits. */
    {
        HANDLE mtx = CreateMutexW(NULL, TRUE, L"Local\\weld-singleton-v1");
        if (!mtx || GetLastError() == ERROR_ALREADY_EXISTS) {
            if (mtx) CloseHandle(mtx);
            return 0;
        }
    }

    /* Per-monitor DPI so toast + overlay don't look blurry on HiDPI
     * displays.  Soft-fail on older Windows (returns NULL). */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    stack_init(&g_stack);

    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = hInst;
    wc.lpszClassName = kClassName;
    if (!RegisterClassW(&wc)) return 1;

    /* HWND_MESSAGE creates a message-only window: no z-order, no
     * taskbar entry, still receives window messages. */
    hwnd = CreateWindowExW(0, kClassName, L"weld",
                           0, 0, 0, 0, 0,
                           HWND_MESSAGE, NULL, hInst, NULL);
    if (!hwnd) return 1;

    if (tray_install(hwnd) != 0)  { DestroyWindow(hwnd); return 1; }
    if (toast_init(hInst) != 0)   { tray_remove(hwnd); DestroyWindow(hwnd); return 1; }
    if (overlay_init(hInst) != 0) { toast_shutdown(); tray_remove(hwnd); DestroyWindow(hwnd); return 1; }

    dbg(L"startup");

    if (hook_install(hwnd) != 0) {
        dbg(L"hook install FAILED");
        overlay_shutdown();
        toast_shutdown();
        tray_remove(hwnd);
        DestroyWindow(hwnd);
        return 1;
    }
    dbg(L"hook installed");

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        /* If the overlay has just closed, pick up its result BEFORE
         * dispatching the next message.  This is a no-op on the common
         * path. */
        if (!overlay_is_open()) handle_overlay_result();

        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
