# The Python GUI, retired

This is the first GUI of this repository, written in wxPython on 2026-12-18
and archived on 2026-12-20 at the author's decision. **The native one in
`gui-native/` replaces it and is the only GUI in use.** Nothing builds, tests
or ships what is in this folder.

| File | What it was |
|---|---|
| `stspeech_gui.py` | the GUI (was `gui/stspeech_gui.py`) |
| `stspeech_gui.spec` | its PyInstaller recipe (was `gui/stspeech_gui.spec`) |
| `test_gui.py` | its checks (was `tools/test_gui.py`) |

Why it was replaced: the native program is one file of about 234 KB that needs
nothing installed, where this one needed Python and wxPython, or a packaged
executable of about 16 MB. The native one has the same controls, the same Alt
keys and shortcuts, and the same audio.

The files are as they were, so their paths still mean the old folders, and the
PyInstaller recipe will not work from here. On 2026-12-20 the checks still
passed, run from the top of the repository with the library built
(Git Bash on Windows):

```
PYTHONPATH="python;archive/python-gui" python archive/python-gui/test_gui.py
```

`python/` was not archived: the NVDA add-on uses it.

By dengopaiv, written with Claude; MIT, as `LICENSE`.
