# NOTICE

Who made each part of this repository, and on what terms. Written 2026-12-18
on the `nvda-gui` branch of `dengopaiv/stspeech`, from the README's own
account (History, Provenance, Credits); nothing here goes beyond what that
account says.

| Part | Whose | Terms |
|---|---|---|
| The synthesiser itself: the rules, the phoneme table, the algorithms the C transcribes (`src/*.def`, and the logic of `src/textrules.c`, `phonemes.c`, `speechlist.c`) | A.D. Beveridge and M.N. Day, 1986 | Never officially released. The authors sold it in 1986; the current rights holder is not known. A.D. Beveridge has said he cannot give permission, as he does not own it, and does not object. No permission has been granted and none refused. See the README, "Provenance". |
| `original/STSPEECH.TOS` | The same | The same. |
| `original/STSPEECH.s` | A Ghidra listing of `STSPEECH.TOS`, made with `tools/ghidra/` | Machine output over the program above. |
| `original/STSPEECH_earx.s` | Partly disassembler output, partly hand-written; the hand-written sound routines most likely Earx's (2006), per the README | No terms stated. |
| `stspeech/stspeech.exe` | Stefan Stenzel's Windows adaption, which carries the original 68000 code and Neill Corlett's Starscream 680x0 emulation library | No terms stated in this repository. |
| `stspeech/stspeech.exe.c` | A decompilation of the above | Machine output over it. |
| The C port in `src/` (except the next row), `tools/` scripts that predate the next row, `CMakeLists.txt`'s program target, `.github/` | Ben Baker, 2026, building on Andy Gaunt's svnSpeech and Stefan Stenzel's C | MIT, `LICENSE`. |
| `src/stspeech_api.c`, `src/stspeech_api.h`, `src/stspeech_numbers.c`, the `stspeech_api` and `stspeech_gui` targets in `CMakeLists.txt`, `gui-native/`, `python/`, `nvda/`, `archive/`, `tools/test_*.py`, `tools/build_addon.py`, `tools/measure_clicks.py`, `docs/`, `CHANGELOG.md`, this file; and the small changes to `src/render.c` / `render.h` and `src/phonemes.c` / `phonemes.h` that `docs/nvda-and-gui.md` §2 and `docs/clicks.md` §5 list | dengopaiv, 2026-12-18 and 2026-12-20, written with Claude | MIT, under the same `LICENSE`. |

The native GUI follows the native GUI of the author's own TechnoBeach project,
and its keyboard test that project's. The add-on's driver follows the author's
klattschNative add-on. All of that is the author's own work. Nothing of
TechnoBeach's engine is here.

What the built products contain: the NVDA add-on and `stspeech_gui.exe` carry
the compiled C port and the library interface. The add-on also carries its
Python driver and Ben Baker's `LICENSE`, as `LICENSE.txt`; the GUI is a single
file, so `tools/build_addon.py` puts `LICENSE.txt` beside it in `dist/`, and
anyone passing the program on should send that with it. They do not carry
`STSPEECH.TOS`, `stspeech.exe` or any disassembly.

NVDA itself, whose modules `tools/test_driver.py` loads from an installed copy
for testing, is NV Access's, under the GPL; nothing of it is in this
repository or in the add-on.
