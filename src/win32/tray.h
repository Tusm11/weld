#ifndef WELD_TRAY_H
#define WELD_TRAY_H

#include <windows.h>

#define WM_WELD_TRAY (WM_APP + 1)

#define IDM_WELD_AUTOSTART 1001
#define IDM_WELD_QUIT      1002

int  tray_install(HWND hwnd);
void tray_remove (HWND hwnd);
void tray_show_menu(HWND hwnd);
void tray_set_tip(const WCHAR *tip);

#endif
