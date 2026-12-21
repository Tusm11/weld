#include "autostart.h"
#include <windows.h>

static const WCHAR kRunKey[]  = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR kValueName[] = L"weld";

int autostart_is_enabled(void)
{
    HKEY hk;
    LONG r;
    DWORD type, cb = 0;

    r = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &hk);
    if (r != ERROR_SUCCESS) return 0;

    r = RegQueryValueExW(hk, kValueName, NULL, &type, NULL, &cb);
    RegCloseKey(hk);
    return (r == ERROR_SUCCESS && type == REG_SZ) ? 1 : 0;
}

int autostart_enable(void)
{
    HKEY  hk;
    LONG  r;
    WCHAR path[MAX_PATH + 2];

    if (!GetModuleFileNameW(NULL, path + 1, MAX_PATH)) return 1;
    path[0]            = L'"';
    path[wcslen(path)] = L'"';
    path[wcslen(path) + 1] = L'\0';
    /* path is now "..full path..exe" with quotes around it */

    r = RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, NULL, 0,
                        KEY_SET_VALUE, NULL, &hk, NULL);
    if (r != ERROR_SUCCESS) return 1;

    r = RegSetValueExW(hk, kValueName, 0, REG_SZ,
                       (const BYTE *)path,
                       (DWORD)((wcslen(path) + 1) * sizeof(WCHAR)));
    RegCloseKey(hk);
    return (r == ERROR_SUCCESS) ? 0 : 1;
}

int autostart_disable(void)
{
    HKEY hk;
    LONG r;

    r = RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &hk);
    if (r != ERROR_SUCCESS) return 1;
    r = RegDeleteValueW(hk, kValueName);
    RegCloseKey(hk);
    return (r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND) ? 0 : 1;
}
