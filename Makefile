# MinGW build. Use build.bat for MSVC.

CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Os -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -municode
LDFLAGS = -mwindows -luser32 -lshell32 -lgdi32 -s

SRC     = src/main.c src/win32/tray.c src/win32/hook.c src/win32/clipboard.c src/core/stack.c
OUT     = weld.exe

all: $(OUT)

$(OUT): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(OUT) $(LDFLAGS)
	@echo Built $(OUT)

clean:
	-del /Q $(OUT) 2>nul || true
	-rm -f $(OUT) 2>/dev/null || true

.PHONY: all clean
