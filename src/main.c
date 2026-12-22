/*
 * weld - a tiny Windows clipboard tool that merges successive copies.
 * main.c: entry point, window procedure, stacking state machine.
 *
 * Shortcuts:
 *   Ctrl+C                  single press - normal copy, we don't touch it
 *   Ctrl+C, Ctrl+C          within DOUBLE_TAP_MS: arm stacking;
 *                           the first real clipboard update is item 1
 *   Ctrl+C (while stacking) arm capture of the next clipboard update
 *   Ctrl+Space              open the picker overlay to paste a subset
 *   Ctrl+V                  exit stacking (system pastes merged content)
 *   Esc                     exit stacking, clear stack, no paste
 *
 * Capture is EVENT-DRIVEN, not timed.  We register for clipboard
 * updates with AddClipboardFormatListener and read in the handler
 * for WM_CLIPBOARDUPDATE.  A pending_capture flag set by Ctrl+C
 * tells the handler whether the update was user-driven (so we should
 * push it) or incidental (ignore).  A self_write flag tells the
 * handler to skip the update we trigger ourselves when writing the
 * merged content back to the clipboard - without it we'd loop.
 *
 * Threading: everything runs on the main thread.  The LL keyboard
 * hook callback runs on the system input thread, but it only calls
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
 * 400ms matches the Windows system double-click default. */
#define DOUBLE_TAP_MS   400

/* How long after a Ctrl+C we'll still accept a clipboard update as
 * belonging to that keypress.  Beyond this the pending flag expires
 * so a stray later update doesn't get captured. */
#define CAPTURE_WINDOW_MS 500

static const WCHAR kClassName[] = L"WeldHiddenWindow";

static Stack      g_stack;
static int        g_mode_active       = 0;
static ULONGLONG  g_last_ctrl_c_tick  = 0;

/* Set by handle_ctrl_c when stacking is active; cleared when the
 * matching WM_CLIPBOARDUPDATE arrives (or when it times out). */
static ULONGLONG  g_pending_capture_tick = 0;

/* Set right before we write the merged clipboard back ourselves;
 * cleared when the resulting WM_CLIPBOARDUPDATE is observed.  Keeps
 * us from reacting to our own updates and looping. */
static int        g_self_write           = 0;

/* --- debug logging ------------------------------------------------- */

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
    g_last_ctrl_c_tick     = 0;
    g_pending_capture_tick = 0;
    dbg_fmt(L"mode OFF (%s)", reason);
    update_tip();
}

/* Called from WM_CLIPBOARDUPDATE when we've verified the update is
 * user-driven (not our own, not incidental).  Reads the clipboard,
 * pushes to the stack, and writes the merged result back. */
static void capture_clipboard_now(void)
{
    WCHAR  *text;
    size_t  len;
    WCHAR   toast[64];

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
            /* Suppress the next WM_CLIPBOARDUPDATE so we don't react
             * to our own write. */
            g_self_write = 1;
            if (clipboard_write_text(merged, merged_len) == 0) {
                dbg_fmt(L"stack: merged %zu chars to clipboard", merged_len);
            } else {
                dbg(L"stack: merge write FAILED");
                g_self_write = 0;  /* write didn't go out, don't swallow */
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
        /* In stacking: arm capture.  The real work happens when
         * WM_CLIPBOARDUPDATE arrives with the new content. */
        g_pending_capture_tick = now;
        g_last_ctrl_c_tick     = now;
        return;
    }

    /* Outside mode: a lone Ctrl+C is left to the OS.  We record the
     * tick so a follow-up press within DOUBLE_TAP_MS can arm stacking. */
    if (g_last_ctrl_c_tick != 0 &&
        (now - g_last_ctrl_c_tick) <= DOUBLE_TAP_MS)
    {
        dbg(L"double-tap detected -> mode ON");
        g_mode_active = 1;
        stack_clear(&g_stack);
        update_tip();
        /* Arm capture for the clipboard update this second Ctrl+C
         * produced; its content becomes item 1. */
        g_pending_capture_tick = now;
    }
    g_last_ctrl_c_tick = now;
}

static void handle_clipboard_update(void)
{
    ULONGLONG now = GetTickCount64();

    if (g_self_write) {
        /* This update is the one we just produced - ignore. */
        g_self_write = 0;
        return;
    }

    if (!g_mode_active) return;

    if (g_pending_capture_tick == 0) {
        /* Some other app changed the clipboard while we were stacking,
         * without a Ctrl+C from us.  Don't capture random updates. */
        return;
    }

    if ((now - g_pending_capture_tick) > CAPTURE_WINDOW_MS) {
        /* The Ctrl+C that armed this was too long ago; the update
         * probably isn't ours.  Drop the flag and skip. */
        g_pending_capture_tick = 0;
        return;
    }

    g_pending_capture_tick = 0;
    capture_clipboard_now();
}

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
    case WM_CLIPBOARDUPDATE:
        handle_clipboard_update();
        return 0;

    case WM_WELD_TRAY:
        if (lp == WM_RBUTTONUP) tray_show_menu(hwnd);
        return 0;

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
        RemoveClipboardFormatListener(hwnd);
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

    /* Single-instance guard. */
    {
        HANDLE mtx = CreateMutexW(NULL, TRUE, L"Local\\weld-singleton-v1");
        if (!mtx || GetLastError() == ERROR_ALREADY_EXISTS) {
            if (mtx) CloseHandle(mtx);
            return 0;
        }
    }

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    stack_init(&g_stack);

    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = hInst;
    wc.lpszClassName = kClassName;
    if (!RegisterClassW(&wc)) return 1;

    hwnd = CreateWindowExW(0, kClassName, L"weld",
                           0, 0, 0, 0, 0,
                           HWND_MESSAGE, NULL, hInst, NULL);
    if (!hwnd) return 1;

    if (tray_install(hwnd) != 0)  { DestroyWindow(hwnd); return 1; }
    if (toast_init(hInst) != 0)   { tray_remove(hwnd); DestroyWindow(hwnd); return 1; }
    if (overlay_init(hInst) != 0) { toast_shutdown(); tray_remove(hwnd); DestroyWindow(hwnd); return 1; }

    /* Subscribe to clipboard changes.  Message-only windows (HWND_MESSAGE)
     * are supported targets for this. */
    if (!AddClipboardFormatListener(hwnd)) {
        dbg(L"AddClipboardFormatListener FAILED");
        overlay_shutdown();
        toast_shutdown();
        tray_remove(hwnd);
        DestroyWindow(hwnd);
        return 1;
    }

    dbg(L"startup");

    if (hook_install(hwnd) != 0) {
        dbg(L"hook install FAILED");
        RemoveClipboardFormatListener(hwnd);
        overlay_shutdown();
        toast_shutdown();
        tray_remove(hwnd);
        DestroyWindow(hwnd);
        return 1;
    }
    dbg(L"hook installed");

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!overlay_is_open()) handle_overlay_result();
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}
