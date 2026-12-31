# The GUI

`stspeech_gui.exe`, a Windows program in plain Win32 and C++17, with the engine
compiled in. **How to use it: [docs/gui-guide.md](../docs/gui-guide.md).** Why
it is the way it is: [docs/nvda-and-gui.md](../docs/nvda-and-gui.md) section 4.

| File | What it holds |
|---|---|
| `stspeech_gui.cpp` | Everything the program does: text to ASCII, rendering, playing, saving, the dialog procedure, `--selftest`, the message loop |
| `stspeech_gui.rc` | The dialog, the menu, the shortcut keys, the version block |
| `resource.h` | The control and command numbers. `tools/test_gui_native.py` has its own copy of them |
| `stspeech_gui.manifest` | Common Controls 6 and DPI awareness; CMake hands it to the linker |

Build it with `cmake -B build/x64 -A x64` and
`cmake --build build/x64 --config Release`. It needs 64-bit MSVC; with any
other compiler CMake leaves it out, and there is no 32-bit build.

## Rules to keep when changing it

Most of these are there for a keyboard or screen-reader user.
`tools/test_gui_native.py` checks the names and roles, the Alt keys, the Tab
order, the focus and Escape; the rest is for whoever makes the change to keep.

- Standard controls only. Nothing drawn by hand.
- In the `.rc` file, every edit box comes straight after its label. Windows
  names an edit from the static text before it, so anything put between them
  takes the name away. The order of the file is the Tab order.
- No two Alt keys alike, counting the menu bar.
- Never disable the control that has the focus. Speak stays enabled while it is
  speaking.
- Escape stops the speech and never closes the window. That works because the
  shortcut keys are looked at before the dialog's own keys in the message loop.
- Say what happened in the status bar. A message box is only for a failed save.
- A setting that is not what the box shows is never used silently: the box is
  corrected and the status bar says so.
- `ToEngineText` and `python/stspeech_api.py`'s `encode` have to give the same
  ASCII, and `src/stspeech_numbers.c` and `python/stspeech_numbers.py` the same
  words.
- Everything runs on one thread, because the engine is not reentrant.
