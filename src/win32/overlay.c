/*
 * overlay.c - keyboard-driven picker for the current stack.
 *
 * Opened with Ctrl+Space while in stacking mode.  Shows one row per
 * stacked item with a selected/deselected marker.  Keys:
 *   Up / Down       move highlight
 *   Space           toggle highlighted row in/out of the paste set
 *   Enter           close + hand selected merged text back to main.c
 *   Esc             close with no result
 *
 * The overlay is a borderless top-most window.  When it closes, the
 * caller takes the result (if Enter was pressed) and decides what to
 * do with it - this module does NOT touch the clipboard itself.
 */

#include "overlay.h"
#include "clipboard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROW_HEIGHT     22
#define PAD_X          14
#define PAD_Y          10
#define WIDTH         540
#define PREVIEW_CHARS  64

static const WCHAR kClassName[] = L"WeldOverlayWindow";

static HINSTANCE g_inst   = NULL;
static HWND      g_hwnd   = NULL;

/* Snapshot of the stack taken at open time; copies are owned here. */
typedef struct {
    WCHAR *text;
    size_t len;
    int    selected;   /* 1 = will be in the merged output */
} Row;

static Row       g_rows[STACK_MAX_ITEMS];
static size_t    g_row_count = 0;
static size_t    g_cursor    = 0;
static int       g_accepted  = 0;   /* Enter pressed */
static int       g_is_open   = 0;

static void snapshot_free(void)
{
    size_t i;
    for (i = 0; i < g_row_count; i++) {
        free(g_rows[i].text);
        g_rows[i].text = NULL;
    }
    g_row_count = 0;
}

static void snapshot_from_stack(Stack *s)
{
    size_t i;
    snapshot_free();
    for (i = 0; i < s->count; i++) {
        size_t len = s->lens[i];
        WCHAR *copy = (WCHAR *)malloc((len + 1) * sizeof(WCHAR));
        if (!copy) break;
        memcpy(copy, s->items[i], (len + 1) * sizeof(WCHAR));
        g_rows[g_row_count].text     = copy;
        g_rows[g_row_count].len      = len;
        g_rows[g_row_count].selected = 1;
        g_row_count++;
    }
    g_cursor = 0;
}

/* Turn newlines/tabs into visible dots so the preview stays on one line. */
static void preview_of(const WCHAR *src, size_t src_len,
                       WCHAR *dst, size_t dst_cap)
{
    size_t n = src_len < PREVIEW_CHARS ? src_len : PREVIEW_CHARS;
    size_t i;
    if (dst_cap == 0) return;
    if (n > dst_cap - 1) n = dst_cap - 1;
    for (i = 0; i < n; i++) {
        WCHAR c = src[i];
        if (c == L'\n' || c == L'\r' || c == L'\t') c = L'\u00B7'; /* middle dot */
        dst[i] = c;
    }
    dst[n] = L'\0';
}

static void paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC         hdc;
    RECT        rc;
    HBRUSH      bg;
    HFONT       font, old_font;
    size_t      i;
    WCHAR       line[256];
    WCHAR       preview[PREVIEW_CHARS + 1];

    hdc = BeginPaint(hwnd, &ps);
    GetClientRect(hwnd, &rc);

    bg = CreateSolidBrush(RGB(28, 28, 28));
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);

    font = CreateFontW(15, 0, 0, 0, FW_NORMAL, 0, 0, 0,
                       ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_MODERN, L"Consolas");
    old_font = (HFONT)SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);

    for (i = 0; i < g_row_count; i++) {
        int y = PAD_Y + (int)i * ROW_HEIGHT;

        if (i == g_cursor) {
            RECT   hl = { PAD_X / 2, y - 2,
                          rc.right - PAD_X / 2, y + ROW_HEIGHT - 2 };
            HBRUSH hb = CreateSolidBrush(RGB(60, 60, 70));
            FillRect(hdc, &hl, hb);
            DeleteObject(hb);
        }

        preview_of(g_rows[i].text, g_rows[i].len,
                   preview, PREVIEW_CHARS + 1);

        _snwprintf_s(line, 256, _TRUNCATE,
                     L"%s [%zu]  %s",
                     g_rows[i].selected ? L"[+]" : L"[ ]",
                     i + 1,
                     preview);

        SetTextColor(hdc,
                     g_rows[i].selected ? RGB(230, 230, 230)
                                        : RGB(130, 130, 130));
        TextOutW(hdc, PAD_X, y, line, (int)wcslen(line));
    }

    /* Footer hint. */
    {
        WCHAR hint[] = L"[Up/Dn] move   [Space] toggle   [Enter] paste   [Esc] cancel";
        SetTextColor(hdc, RGB(140, 140, 140));
        TextOutW(hdc, PAD_X,
                 PAD_Y + (int)g_row_count * ROW_HEIGHT + 6,
                 hint, (int)wcslen(hint));
    }

    SelectObject(hdc, old_font);
    DeleteObject(font);
    EndPaint(hwnd, &ps);
}

/* Build the merged text from selected rows RIGHT NOW and write it
 * to the clipboard before we return.  If we deferred this to the
 * main loop, a user pressing Ctrl+V immediately after Enter would
 * paste the OLD clipboard contents (whatever was staged pre-Enter).
 *
 * Returns 1 if we committed something, 0 if nothing to commit. */
static int commit_selection_to_clipboard(void)
{
    size_t  total = 0, i, selected_count = 0, pos;
    WCHAR  *buf;

    for (i = 0; i < g_row_count; i++) {
        if (g_rows[i].selected) {
            total += g_rows[i].len;
            selected_count++;
        }
    }
    if (selected_count == 0) return 0;
    total += selected_count - 1;  /* '\n' between each */

    buf = (WCHAR *)malloc((total + 1) * sizeof(WCHAR));
    if (!buf) return 0;

    pos = 0;
    {
        size_t printed = 0;
        for (i = 0; i < g_row_count; i++) {
            if (!g_rows[i].selected) continue;
            memcpy(buf + pos, g_rows[i].text,
                   g_rows[i].len * sizeof(WCHAR));
            pos += g_rows[i].len;
            printed++;
            if (printed < selected_count) buf[pos++] = L'\n';
        }
    }
    buf[pos] = L'\0';

    clipboard_write_text(buf, total);
    free(buf);
    return 1;
}

static void close_overlay(int accepted)
{
    if (accepted) commit_selection_to_clipboard();
    g_accepted = accepted;
    g_is_open  = 0;
    ShowWindow(g_hwnd, SW_HIDE);
}

static LRESULT CALLBACK overlay_proc(HWND hwnd, UINT msg,
                                     WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT:
        paint(hwnd);
        return 0;

    case WM_KEYDOWN:
        switch (wp) {
        case VK_UP:
            if (g_cursor > 0) g_cursor--;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case VK_DOWN:
            if (g_cursor + 1 < g_row_count) g_cursor++;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case VK_SPACE:
            if (g_cursor < g_row_count) {
                g_rows[g_cursor].selected = !g_rows[g_cursor].selected;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case VK_RETURN:
            close_overlay(1);
            return 0;
        case VK_ESCAPE:
            close_overlay(0);
            return 0;
        }
        return 0;

    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int overlay_init(HINSTANCE hInst)
{
    WNDCLASSW wc = {0};
    g_inst = hInst;

    wc.lpfnWndProc   = overlay_proc;
    wc.hInstance     = hInst;
    wc.lpszClassName = kClassName;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    if (!RegisterClassW(&wc)) return 1;

    g_hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kClassName, L"weld picker", WS_POPUP | WS_BORDER,
        100, 100, WIDTH, 300,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 1;
    return 0;
}

void overlay_shutdown(void)
{
    snapshot_free();
    if (g_hwnd) { DestroyWindow(g_hwnd); g_hwnd = NULL; }
}

int overlay_open(Stack *src)
{
    RECT work;
    int  h;

    if (!g_hwnd || !src || src->count == 0) return 1;
    if (g_is_open) return 0;

    snapshot_from_stack(src);
    g_cursor   = 0;
    g_accepted = 0;
    g_is_open  = 1;

    h = PAD_Y * 2 + (int)g_row_count * ROW_HEIGHT + ROW_HEIGHT;

    /* Centered on primary monitor's work area. */
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    SetWindowPos(g_hwnd, HWND_TOPMOST,
                 (work.right  + work.left - WIDTH) / 2,
                 (work.bottom + work.top  - h)     / 2,
                 WIDTH, h, 0);

    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    SetFocus(g_hwnd);
    InvalidateRect(g_hwnd, NULL, TRUE);
    return 0;
}

int overlay_is_open(void) { return g_is_open; }

void overlay_handle_key(unsigned int vk)
{
    if (!g_is_open) return;
    switch (vk) {
    case VK_UP:
        if (g_cursor > 0) g_cursor--;
        InvalidateRect(g_hwnd, NULL, FALSE);
        break;
    case VK_DOWN:
        if (g_cursor + 1 < g_row_count) g_cursor++;
        InvalidateRect(g_hwnd, NULL, FALSE);
        break;
    case VK_SPACE:
        if (g_cursor < g_row_count) {
            g_rows[g_cursor].selected = !g_rows[g_cursor].selected;
            InvalidateRect(g_hwnd, NULL, FALSE);
        }
        break;
    case VK_RETURN:
        close_overlay(1);
        break;
    case VK_ESCAPE:
        close_overlay(0);
        break;
    }
}

int overlay_take_result(WCHAR **out_text, size_t *out_len)
{
    size_t  total = 0, sep_len = 1, i, selected_count = 0, pos;
    WCHAR  *buf;

    if (out_text) *out_text = NULL;
    if (out_len)  *out_len  = 0;
    if (!g_accepted) { snapshot_free(); return 1; }

    for (i = 0; i < g_row_count; i++) {
        if (g_rows[i].selected) {
            total += g_rows[i].len;
            selected_count++;
        }
    }
    if (selected_count == 0) { snapshot_free(); return 1; }
    total += sep_len * (selected_count - 1);

    buf = (WCHAR *)malloc((total + 1) * sizeof(WCHAR));
    if (!buf) { snapshot_free(); return 1; }

    pos = 0;
    {
        size_t printed = 0;
        for (i = 0; i < g_row_count; i++) {
            if (!g_rows[i].selected) continue;
            memcpy(buf + pos, g_rows[i].text,
                   g_rows[i].len * sizeof(WCHAR));
            pos += g_rows[i].len;
            printed++;
            if (printed < selected_count) {
                buf[pos++] = L'\n';
            }
        }
    }
    buf[pos] = L'\0';

    snapshot_free();
    if (out_text) *out_text = buf;
    if (out_len)  *out_len  = total;
    return 0;
}
