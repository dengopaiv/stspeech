# Tools

Run them from the top of the repository.

| Script | What it does | Needs | Writes |
|---|---|---|---|
| `build_addon.py` | Builds from clean, runs the three tests below, and leaves both products in `dist/` | Visual Studio with C++, CMake, Python, `markdown`, `comtypes`, NVDA installed (see below) | `build/x64/`, `dist/` |
| `test_api.py` | The library against `stspeech -W`, byte for byte, on 15 lines; then rate, pitch, index marks, line cutting, numbers, and no thump at the start of a line | A build in `build/x64`, or `--exe` and `--lib` | Temporary files |
| `test_driver.py` | The add-on's driver with NVDA's own command classes, outside NVDA | The library; 64-bit NVDA installed, or `--nvda DIR`. **Without NVDA it skips and still exits 0** | Temporary files |
| `test_gui_native.py` | The real `stspeech_gui.exe`, on a desktop of its own: audio, names and roles, Tab order, shortcuts, the Save dialog | Windows, the library, `comtypes` | Temporary files |
| `measure_clicks.py` | The tables in `docs/clicks.md`. Measures only: no pass or fail | CMake, a C compiler | Temporary files |
| `extract_st_tables.py` | Ben Baker's: makes `src/stwave.h` from `original/STSPEECH.TOS` | Python | `src/stwave.h` |
| `ghidra/` | Ben Baker's: makes `original/STSPEECH.s`; has its own README | Ghidra | |

```
pip install markdown comtypes
python tools/build_addon.py
```

The tests make no sound and take no focus, so they can run while someone is
working with a screen reader: the command line program runs with SDL's dummy
audio driver, the driver test has a player that only keeps the samples, and the
GUI test sets the volume to 0 on a desktop nobody sees.

`build_addon.py` stops at the first failure. `--keep-build` reuses the last
build, for trying things; what is meant to be used is made without it. It
deletes and remakes `build/x64` and overwrites its own products in `dist/`. An
older version's `.nvda-addon` has another name and stays there until someone
removes it. The compiler does not
make the same bytes twice, so the SHA-256 sums it prints are different for
every build of the same source.
