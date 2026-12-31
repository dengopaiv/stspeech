# The NVDA add-on

`stspeechAtari`, a speech synthesizer for 64-bit NVDA 2026.1 and later.

| File | What it is |
|---|---|
| `manifest.ini` | Name, version, and the NVDA versions it is for |
| `doc/en/readme.md` | **The user's documentation.** The build turns it into the `readme.html` that NVDA's Add-on Store opens under Help |
| `synthDrivers/stspeechAtari/__init__.py` | The driver: NVDA's calls on one side, the library on one worker thread on the other |

This folder is not the add-on by itself. The driver needs
`python/stspeech_api.py`, `python/stspeech_numbers.py` and the built
`stspeech_api.dll` beside it, and `tools/build_addon.py` is what puts them
together, tests the result and writes
`dist/stspeechAtari-<version>.nvda-addon`.

How the driver works and why is in
[docs/nvda-and-gui.md](../docs/nvda-and-gui.md) section 5. In short, when
changing it:

- `speak()` and `cancel()` only queue and return. All engine calls are on the
  worker thread.
- A failed utterance still reports its index marks, or say-all waits forever.
- The closing half of a pitch command has to be obeyed, or the voice stays high
  after a capital.
- Anything that changes the sound or the behaviour gets a new version in
  `manifest.ini` and an entry in [CHANGELOG.md](../CHANGELOG.md).
- `lastTestedNVDAVersion` is the NVDA whose modules `tools/test_driver.py` was
  run against. Raise it only after running the test against a newer one.
