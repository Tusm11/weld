/*
 * toast.c - transient status popup.
 *
 * A layered borderless window that appears briefly in the bottom-right
 * of the primary monitor.  Non-interactive: WS_EX_NOACTIVATE + mouse
 * pass-through so clicks go to whatever is behind it.
 */

#include "toast.h"
#include <stdio.h>

#define TOAST_LIFE_MS   1500
#define TOAST_PAD_X     14
#define TOAST_PAD_Y     8
#define TOAST_MARGIN    20     /* distance from screen edge */
#define TOAST_TIMER_ID  1

static const WCHAR kClassName[] = L"WeldToastWindow";

static HINSTANCE g_inst = NULL;
static HWND      g_hwnd = NULL;
static WCHAR     g_text[128];

static void paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC         hdc;
    RECT        rc;
    HBRUSH      bg;
    HFONT       font, old_font;
    SIZE        text_sz;

    hdc = BeginPaint(hwnd, &ps);
    GetClientRect(hwnd, &rc);

    /* Background: near-black. */
    bg = CreateSolidBrush(RGB(32, 32, 32));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    font = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0, 0, 0,
                       ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    old_font = (HFONT)SelectObject(hdc, font);

    SetTextColor(hdc, RGB(240, 240, 240));
    SetBkMode   (hdc, TRANSPARENT);

    GetTextExtentPoint32W(hdc, g_text, (int)wcslen(g_text), &text_sz);
    TextOutW(hdc,
             (rc.right  - text_sz.cx) / 2,
             (rc.bottom - text_sz.cy) / 2,
             g_text, (int)wcslen(g_text));

    SelectObject(hdc, old_font);
    DeleteObject(font);
    EndPaint(hwnd, &ps);
}

static LRESULT CALLBACK toast_proc(HWND hwnd, UINT msg,
                                   WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        paint(hwnd);
        return 0;
    case WM_TIMER:
        if (wp == TOAST_TIMER_ID) {
            KillTimer(hwnd, TOAST_TIMER_ID);
            ShowWindow(hwnd, SW_HIDE);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int toast_init(HINSTANCE hInst)
{
    WNDCLASSW wc = {0};
    g_inst = hInst;

    wc.lpfnWndProc   = toast_proc;
    wc.hInstance     = hInst;
    wc.lpszClassName = kClassName;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    if (!RegisterClassW(&wc)) return 1;

    /* Pre-create the window hidden; show/hide on demand. */
    g_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
        WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
        kClassName, L"", WS_POPUP,
        0, 0, 200, 40,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 1;

    /* Slight transparency on the whole window. */
    SetLayeredWindowAttributes(g_hwnd, 0, 235, LWA_ALPHA);
    return 0;
}

void toast_shutdown(void)
{
    if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = NULL; }
}

void toast_show(const WCHAR *text)
{
    HDC       hdc;
    HFONT     font, old_font;
    SIZE      text_sz;
    int       w, h;
    RECT      work;

    if (!g_hwnd || !text) return;

    lstrcpynW(g_text, text, 128);

    /* Measure the text with the same font paint() uses. */
    hdc = GetDC(g_hwnd);
    font = CreateFontW(16, 0, 0, 0, FW_NORMAL, 0, 0, 0,
                       ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    old_font = (HFONT)SelectObject(hdc, font);
    GetTextExtentPoint32W(hdc, g_text, (int)wcslen(g_text), &text_sz);
    SelectObject(hdc, old_font);
    DeleteObject(font);
    ReleaseDC(g_hwnd, hdc);

    w = text_sz.cx + TOAST_PAD_X * 2;
    h = text_sz.cy + TOAST_PAD_Y * 2;

    /* Bottom-right of the primary monitor's work area. */
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SetWindowPos(g_hwnd, HWND_TOPMOST,
                 work.right  - w - TOAST_MARGIN,
                 work.bottom - h - TOAST_MARGIN,
                 w, h,
                 SWP_NOACTIVATE);

    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    InvalidateRect(g_hwnd, NULL, TRUE);

    /* Restart the auto-hide timer. */
    KillTimer(g_hwnd, TOAST_TIMER_ID);
    SetTimer (g_hwnd, TOAST_TIMER_ID, TOAST_LIFE_MS, NULL);
}
