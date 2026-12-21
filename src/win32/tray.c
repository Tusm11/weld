#include "tray.h"
#include "autostart.h"
#include <shellapi.h>

#define TRAY_UID 1

static NOTIFYICONDATAW g_nid = {0};
static int             g_installed = 0;

int tray_install(HWND hwnd)
{
    g_nid.cbSize           = sizeof(g_nid);
    g_nid.hWnd             = hwnd;
    g_nid.uID              = TRAY_UID;
    g_nid.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_WELD_TRAY;
    g_nid.hIcon            = LoadIcon(NULL, IDI_APPLICATION);
    lstrcpynW(g_nid.szTip, L"weld (idle)",
              (int)(sizeof(g_nid.szTip)/sizeof(WCHAR)));

    if (!Shell_NotifyIconW(NIM_ADD, &g_nid)) return 1;
    g_installed = 1;
    return 0;
}

void tray_remove(HWND hwnd)
{
    (void)hwnd;
    if (!g_installed) return;
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    g_installed = 0;
}

void tray_set_tip(const WCHAR *tip)
{
    if (!g_installed || !tip) return;
    g_nid.uFlags = NIF_TIP;
    lstrcpynW(g_nid.szTip, tip,
              (int)(sizeof(g_nid.szTip)/sizeof(WCHAR)));
    Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}

void tray_show_menu(HWND hwnd)
{
    POINT pt;
    HMENU menu;
    UINT  autostart_flag;

    GetCursorPos(&pt);
    menu = CreatePopupMenu();
    if (!menu) return;

    autostart_flag = autostart_is_enabled()
                     ? (MF_STRING | MF_CHECKED)
                     : (MF_STRING);
    AppendMenuW(menu, autostart_flag, IDM_WELD_AUTOSTART, L"Start on boot");
    AppendMenuW(menu, MF_SEPARATOR,   0,                   NULL);
    AppendMenuW(menu, MF_STRING,      IDM_WELD_QUIT,      L"Quit");

    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN,
                   pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(menu);
}
