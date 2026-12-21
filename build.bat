@echo off
REM Build weld.exe with MSVC. Run from a Developer Command Prompt for VS.

if "%VSINSTALLDIR%"=="" (
    echo ERROR: Run this from a "Developer Command Prompt for VS".
    exit /b 1
)

if not exist build mkdir build

set CFLAGS=/nologo /W4 /O1 /Os /GL /MT /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN
set LDFLAGS=/link /LTCG /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF user32.lib shell32.lib gdi32.lib advapi32.lib shcore.lib

set SOURCES=src\main.c src\win32\tray.c src\win32\hook.c src\win32\clipboard.c src\win32\toast.c src\win32\overlay.c src\win32\autostart.c src\core\stack.c

cl %CFLAGS% %SOURCES% /Fe:weld.exe /Fo:build\ %LDFLAGS%

if errorlevel 1 (echo BUILD FAILED & exit /b 1)

echo.
for %%A in (weld.exe) do echo Built weld.exe  (%%~zA bytes)
