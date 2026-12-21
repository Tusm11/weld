@echo off
REM Always run from the repo root (the folder above this script).
pushd "%~dp0.."

if "%VSINSTALLDIR%"=="" (
    echo ERROR: run from a Developer Command Prompt for VS.
    popd & exit /b 1
)

if not exist build mkdir build

set CFLAGS=/nologo /W4 /O1 /MT /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN

cl %CFLAGS% tests\test_stack.c src\core\stack.c /Fe:tests\test_stack.exe /Fo:build\ /link /SUBSYSTEM:CONSOLE

if errorlevel 1 (
    echo TEST BUILD FAILED
    popd & exit /b 1
)

tests\test_stack.exe
set RC=%ERRORLEVEL%
popd
exit /b %RC%
