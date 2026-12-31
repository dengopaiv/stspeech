# Changes

What changed in this fork for someone who uses the NVDA add-on, the GUI or the
library. Ben Baker's own history is in his repository,
<https://github.com/benbaker76/stspeech>; his engine's version is `ST_VERSION`
in `src/version.h` (1.0.0), which this fork has not changed.

The add-on's version is in `nvda/manifest.ini`. The GUI has no version of its
own: its About box and its file properties give the engine's. Neither has been
published as a release; `tools/build_addon.py` makes both.

## Add-on 0.1.1 and the native GUI, 2026-12-20

- **Fixed: the thump at the start of every line.** Each line, and so each
  letter when spelling, began with a jump to more than half of full scale that
  took about a fifth of a second to die away. Commit `a5d0cb9`;
  [docs/clicks.md](docs/clicks.md) has the cause and the measurements. The
  `stspeech.exe` oscillator (`ST_SINE_LUT=OFF`) never had it and is unchanged
  byte for byte.
- **The GUI is now a native Windows program,** one 64-bit file with nothing to
  install, in place of the wxPython one. Same controls, Alt keys, shortcuts and
  audio. Commit `1642a06`. The old one is in `archive/python-gui/`.
- Library: new function `st_api_expand_numbers`. `ST_API_VERSION` stays 1,
  because nothing that was there changed.
- Documentation, after those two commits: a user guide for the GUI
  ([docs/gui-guide.md](docs/gui-guide.md)), this file, and a README in
  `gui-native/`, `nvda/`, `python/` and `tools/`. Corrected: the add-on's
  readme claimed more than is true about matching the original sample for
  sample, and two places said that the `<` marker shortens a phoneme, when it
  lengthens it. `dist/` now also gets the guide and the licence. No change to
  the sound or to what the add-on and GUI do, so the version is still 0.1.1.

## Add-on 0.1.0, the library and the first GUI, 2026-12-18

- The engine as a library, `stspeech_api`, with rate, pitch, inflection and
  volume. At the defaults its audio is what `stspeech -W` writes.
- The NVDA add-on `stspeechAtari`, for 64-bit NVDA 2026.1 and later.
- A GUI in wxPython, since retired.
- Commits `b6752ca`, `bf962f5` and `23cff1e`; the last made numbers as words
  the add-on's default.
