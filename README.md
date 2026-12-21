# weld

A small Windows clipboard tool for devs.

![demo](demo.gif)

Press **Ctrl+C twice** to start stacking. Keep copying. **Ctrl+V** pastes
everything merged. One shortcut, no second thing to remember.

## The problem

For example, you're on LeetCode. Your code fails. You want to paste the code AND the error into chat. Today that's two copies, two pastes, and half the page's nav junk in between. Browser multi-select is unreliable, especially inside code editors like Monaco.

[Note: I faced this problem personally, and that's how I got an idea to build a simple tool that could solve this specific problem. I hope this tool is helpful to other people or devs too.]
[Another Note: You can use this for any applications, except terminal!]

"weld" sits in your tray. Double-tap Ctrl+C to tell it "I'm about to stack"; 
after that, every Ctrl+C appends to an in-memory stack. The clipboard
always holds the current merged version, so Ctrl+V pastes everything at
once.

## Shortcuts

| Keys                | Effect                                              |
|---------------------|-----------------------------------------------------|
| **Ctrl+C**          | Normal copy. weld doesn't touch it.                 |
| **Ctrl+C, Ctrl+C**  | Within 400ms: enter stacking mode, push item 1.     |
| **Ctrl+C** (in mode)| Append current clipboard to the stack.              |
| **Ctrl+Space**      | Open the picker overlay (choose a subset to paste). |
| **Ctrl+V**          | Paste merged stack, exit stacking mode.             |
| **Esc**             | Cancel, clear stack, exit mode.                     |

The tray tooltip shows the current state and item count. A small toast in
the bottom-right flashes each time something's staged.

## Picker overlay (Ctrl+Space)

- `Up` / `Down` - move cursor
- `Space` - toggle item in / out of the paste set
- `Enter` - write the selected subset to the clipboard, close overlay
- `Esc` - cancel, keep stacking

After Enter, press Ctrl+V to paste the subset.

## Build

Needs MSVC (Visual Studio Build Tools) from a "Developer Command Prompt
for VS":

    build.bat

Output: `weld.exe` in the repo root, around 140KB.

With MinGW instead:

    mingw32-make

Run the unit tests:

    tests\build_tests.bat

## How to Install?

No installer. Download `weld.exe`, put it wherever you want, double-click
to run. It sits in the system tray.

Right-click the tray icon for:
- **Start on boot** - toggles an `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\weld` entry
- **Quit**

## Honest known limits

- **Plain text only.** Rich text and images are ignored by the stack.
  Merging formatted text across apps is a mess; weld deliberately
  sidesteps it.
- **UIPI.** The low-level keyboard hook from a non-elevated process
  can't see keys going to elevated windows (an admin terminal, say).
  Run weld as admin if you need it there.
- **Multi-monitor.** Toast and overlay land on the primary monitor's
  work area. Per-monitor positioning is not implemented.
- **Unsigned binary.** SmartScreen warns on first run; click "More
  info" -> "Run anyway" until a signing cert is in place.
- **Not a clipboard history manager.** If that's what you want, see
  `Brumbelow/clipd` (an unrelated project). weld only ever has the
  current session's stack.

## How it works, briefly

- A low-level keyboard hook (`WH_KEYBOARD_LL`) catches Ctrl+C / Ctrl+V /
  Ctrl+Space / Esc system-wide. The callback only calls `PostMessageW`
  so no work runs on the OS input thread.
- A hidden message-only window owns all state and does the real work
  on the main thread.
- On stacking append, the merged content is written back to the
  clipboard immediately. The system paste reads whatever is on the
  clipboard at the moment V is pressed - so by making the clipboard
  always-up-to-date, Ctrl+V "just works" without any paste simulation.
- Single instance via a `Local\weld-singleton-v1` named mutex.

Full source tree:

    src/
      main.c              entry point, state machine
      core/stack.[ch]     pure C stack of WCHAR strings (unit-tested)
      win32/
        tray.[ch]         tray icon + right-click menu
        hook.[ch]         low-level keyboard hook
        clipboard.[ch]    read/write CF_UNICODETEXT
        toast.[ch]        transient bottom-right popup
        overlay.[ch]      keyboard-driven picker window
        autostart.[ch]    HKCU Run registry toggle
    tests/
      test_stack.c        unit tests for core/stack
      build_tests.bat     compile + run the tests

## License

MIT. See LICENSE.
