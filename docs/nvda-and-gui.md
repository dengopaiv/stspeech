# A library, a GUI and an NVDA add-on

Written 2026-12-18 by dengopaiv, with Claude, on branch `nvda-gui` of the fork
`dengopaiv/stspeech`. This document records what was added to Ben Baker's
port, why each piece is the way it is, how it was checked, and what is still
unchecked. Nothing in the engine's behaviour at the default settings changed;
section 6 is the evidence.

**2026-12-20, branch `native-gui`:** the GUI is now a native Windows program,
`gui-native/`, brought over from TechnoBeach's. The wxPython GUI of two days
earlier is retired to `archive/python-gui/`. Sections 2, 4, 6.3, 6.5 and 7 are
rewritten for that. The same day the thump at the start of every line was
found and fixed in `render.c` (`clicks.md`), which **is** a change to the
default sound, and the add-on became 0.1.1 for it. The paragraph above and
section 6.1 are about the work of 2026-12-18.

**Where else to look.** Using the GUI, and the phonemes: `gui-guide.md`. Using
the add-on: `../nvda/doc/en/readme.md`. What changed when: `../CHANGELOG.md`.
What each script needs and does: `../tools/README.md`.

## 1. Why

The author already has an NVDA add-on and a wxPython GUI for the same 1986
synthesiser in another project, TechnoBeach (the private repository
`dengopaiv/TechnoBeach`, folder `stspeech` in the head directory). TechnoBeach
is a *reimplementation*: its own Python and C engines, 22050 Hz, with a CMU
dictionary in front of the rules. This repository is a different and stricter
thing: a transcription of the 68000 program that reproduces `stspeech.exe`
sample for sample, and with the Atari ST's own wave table and hiss by default.
It is said to sound more like the original, so the goal was to give it the
same two front ends.

Nothing was copied from TechnoBeach's engine. What came across is the shape of
the two front ends (the GUI's controls and layout, the add-on's settings) and
lessons recorded in TechnoBeach's tests, named where they apply below.

## 2. What was added

| Path | What it is |
|---|---|
| `src/stspeech_api.h`, `src/stspeech_api.c` | The engine as a library: a queue of text, phonemes, pauses and index marks, rendered in blocks, with rate, pitch, inflection and volume. C17. |
| `CMakeLists.txt` | A second target, `stspeech_api` (a shared library, static C runtime, no SDL). Option `STSPEECH_BUILD_API`, on by default. |
| `src/render.h`, `src/render.c` | One change: the cut-off at the size of `stspeech.exe`'s PCM buffer is a field, `maxSamples`, that `StRenderInit` sets to the old constant. The library raises it. Since 2026-12-20 also the DC blocker's starting level, `clicks.md` section 5. |
| `src/phonemes.h`, `src/phonemes.c` | One change: `convert` returns `CONVERT_FULL` (-4) instead of -1 when BUFFER fills, so the library can tell "too long" from "unspeakable". `speech.c` only tests `!= 0`. |
| `gui-native/` | The GUI: `stspeech_gui.cpp`, the dialog, menu and shortcut keys in `stspeech_gui.rc`, `resource.h`, and a manifest. CMake target `stspeech_gui`, on by default with 64-bit MSVC. |
| `src/stspeech_numbers.c` | Numbers as words in C, for the GUI (`st_api_expand_numbers`). |
| `python/stspeech_api.py` | ctypes binding, for the add-on and the checks. |
| `python/stspeech_numbers.py` | The same numbers as words in Python, for the add-on. |
| `archive/python-gui/` | The retired wxPython GUI, its PyInstaller spec and its checks. |
| `nvda/` | The add-on: `manifest.ini`, `synthDrivers/stspeechAtari/__init__.py`, `doc/en/readme.md`. |
| `tools/test_api.py`, `tools/test_gui_native.py`, `tools/test_driver.py` | The checks, section 6. |
| `tools/build_addon.py` | Clean build, all checks, `dist/stspeechAtari-<version>.nvda-addon` and `dist/stspeech_gui.exe`, with the GUI's guide and the licence. |
| `docs/gui-guide.md`, `CHANGELOG.md`, and a `README.md` in `gui-native/`, `nvda/`, `python/` and `tools/` | The user guide for the GUI, the changes, and what is in each folder. |

Everything new is MIT, the repository's licence, with Ben Baker's copyright
notice kept in `LICENSE` and shipped in the add-on as `LICENSE.txt`. `NOTICE.md`
names who made each part of the repository and on what terms.

## 3. The library

`src/stspeech_api.h` is the contract; this is the reasoning behind it.

### 3.1 The pipeline is untouched

The library calls exactly what `speech.c` calls, in the same order:
`convstring`, `convert`, `dotrans`, `setpitch`, `add_extra`, `setlength`,
`tweaklength`, `BuildListSt`, then `StRenderInit` and `StRenderRead`. It does
not link `speech.c` or `audio.c`, because those play through SDL; the caller
plays the audio. It keeps its own phoneme list buffer (`g_ppl`) the way
`speech.c` keeps `Ppl`.

The engine's working state is global (the phoneme list, `Maxppl`, the rule
matcher), so the library is one thread at a time across all handles. The
binding has one module-wide lock; the add-on drives the library from a single
worker thread.

### 3.2 Long input is cut into lines the original could read

The original reads one line of at most 255 characters (`main.c` reads 254 and
`convstring` keeps `CONVSTRING_MAX` = 256), and abandons the whole line,
silently, if it expands to more than 256 phonemes (`PPL_MAX`). NVDA hands over
paragraphs.

`SayLine` therefore cuts text that would not fit. A piece is at most 240
characters (`LINE_MAX_CHARS`); `FindCut` picks the last sentence end followed
by a blank inside that window, failing that the last other mark (`,)]}"-`),
failing that the last blank, failing that the window edge. If a piece of 240
or fewer characters still overflows BUFFER (`convert` returns `CONVERT_FULL`),
it is cut again the same way, inside itself. Blanks at the edges of each piece
are dropped, so each is what someone would have typed.

Text that fits is never cut, and each piece is spoken exactly as the original
speaks that text typed alone, with the melody into its final mark and the
usual 256 samples of silence after it. `tools/test_api.py` checks this both
ways: a 731-character paragraph of twelve 61-character sentences becomes four
lines of three sentences, and its audio is byte for byte four times the audio
of those three sentences said on their own.

A line in phoneme input that contains something that is not a phoneme is
abandoned as the original does, and comes out as the 256-sample tail of
silence that `stspeech.exe` plays for an empty list. It is not cut further.

### 3.3 Rate, pitch and inflection

The original has none of these. They are added so that the default (1.0 for
each) changes nothing, not one bit, and each is built from what the speech
list already means:

- A frame of the speech list is one glottal period. Its first byte,
  `PitchPeriod`, is both how long the frame lasts (6 samples per unit at
  44100 Hz) and, because every frame restarts the oscillators, the pitch of
  the voice. The formants are oscillator steps per sample and do not depend
  on it.
- **Pitch and inflection** (`Repitch`) rewrite `PitchPeriod` after
  `BuildListSt`: the distance from the resting period 0x42 (`ST_BASE_PITCH`)
  is multiplied by the inflection factor, and the result divided by the pitch
  factor, rounded, and kept within 12..255 units. Formants stay put, as on a
  real voice.
- **Rate** (`ScaleLengths`) scales the phoneme lengths in the phoneme list,
  after `tweaklength` and before `BuildListSt`, by pitch / rate. A higher pitch
  makes every frame shorter, so a phoneme needs proportionally more frames to
  last as long; a faster rate needs fewer. The rounding carries its remainder
  from one phoneme to the next so the line as a whole comes out right; any
  phoneme that had a length keeps at least one frame; zero lengths stay zero;
  and no length goes above 100 frames, because `PPL.length` is a signed byte
  and `ShapePitchBeforeMark` adds lengths in a signed byte, as the 68000 does.
  The original's own `>` marker shortens a phoneme the same way
  (`setlength`: `1 + l/2`; `<` lengthens it), so the list builder is being asked for nothing it
  was not designed to do.

At 1.0, `Repitch` and `ScaleLengths` return without touching anything.

**The first version did rate differently, and it was replaced on the same
day.** It left the phoneme list alone and played each re-pitched frame once,
twice or not at all, from a running total of time owed against time played
(pitch-synchronous overlap-add with nothing to overlap, since frames are
whole periods). It kept the list builder out of it and measured well for
length (rate 2.0 gave a length ratio of 1.995, rate 3.0 gave 2.973). But
`phonemes.def` gives stop bursts a single frame (`T1`, `K1` are 1 frame long)
and at twice the speed such a frame had an even chance of being dropped, so
consonants would come and go. Scaling lengths keeps every phoneme. The cost is
that the length at speed is a little less exact where the one-frame floor
holds a phoneme up (below).

Measured with the present method on "It is a hot pot, but the cat took it to
the top." (length at 1.0 divided by length at the setting):

| rate | ratio | | rate, pitch | ratio |
|---|---|---|---|---|
| 0.5 | 0.503 | | 0.5, 0.5 | 0.500 |
| 1.5 | 1.492 | | 3.0, 0.5 | 2.743 |
| 2.0 | 1.979 | | 0.5, 2.0 | 0.504 |
| 3.0 | 2.979 | | 3.0, 2.0 | 2.969 |
| 4.0 | 3.982 | | | |

3.0 at half pitch is the one-frame floor at work: at half the pitch each
frame lasts twice as long, so lengths are scaled by 0.5 / 3 and many one-frame
phonemes cannot shrink. Pitch alone keeps the length within 1%
(`tools/test_api.py`: 0.990 at 0.5, 1.003 at 2.0).

Two side effects, both accepted. The melody into a mark is drawn over at most
20 frames (`ShapePitchBeforeMark`), so at a fast rate it covers more phonemes
and at a slow rate fewer. And inflection moves the average period slightly,
which moves the length by a percent or two.

### 3.4 The queue

`st_api_text`, `st_api_phonemes`, `st_api_pause` and `st_api_index` append to
a queue; `st_api_render` pulls samples out of it in blocks and stops early at
an index mark, returning the samples before it and the mark. Settings are
captured when something is queued, so a pitch change between two pieces of
text affects only the second, which is how NVDA's prosody commands work.
Every line is turned into its speech list when it is queued (cheap) and
rendered only as it is read, so a long queue costs nine bytes a frame.

The renderer's cut-off at 440744 samples (the size of `stspeech.exe`'s PCM
area, about 10 seconds) is raised for queued lines. A slow rate can take a
line past it, and the cut-off is `stspeech.exe`'s, not the ST's. At the
default rate no line the library makes gets near it.

## 4. The GUI

`gui-native/`, plain Win32 in C++, built by CMake into `stspeech_gui.exe`: one
64-bit file of about 234 KB with the engine and the C runtime inside, so it
runs on a bare Windows with nothing installed. It is C++ because it is a GUI
(head `CLAUDE.md` §4); the engine it links is the same C as everywhere else.

It is TechnoBeach's native GUI (`gui-native/` there, about 900 lines of Win32
over TechnoBeach's C engine) brought to this engine, with the controls, Alt
keys and shortcuts of the wxPython GUI, so nothing moves for anyone who had
used that. Rate, pitch, inflection and volume are percentages of the original
(100 everywhere is the original voice), where TechnoBeach has ISR periods and
a subframe factor this engine does not have. TechnoBeach's 2.7 MB dictionary
and its inline `%n` and `!n` commands have no counterpart here.

| Control | Keys | |
|---|---|---|
| Text to speak | Alt+T | Multi-line. Enter is a new line; Tab moves on; Ctrl+A selects all. |
| Phoneme input | Alt+P | The text box holds phonemes, as after `.` on the command line, and its label says so. |
| Read numbers as words | Alt+W | Off by default; the original reads digits one by one. |
| Rate, Pitch, Inflection, Volume (%) | Alt+R, I, N, V | Edit boxes with up and down arrows, 25–400, 50–200, 0–200, 0–100. |
| Speak / Stop | Alt+S / Alt+O, also F5 / Escape | Speak is the default button. |
| Convert to phonemes | Alt+C, Ctrl+P | Replaces the text and turns phoneme input on. |
| Save audio as WAV | Alt+A, Ctrl+S | 44100 Hz, 16 bit, mono. The RIFF size field is the standard one, not `stspeech.exe`'s (section 6.1). |
| Phonemes spoken | Alt+K | Read only, still a tab stop, so it can be read character by character. |
| Reset to the original | Ctrl+0 | In the Speech menu. |

Messages go to the status bar (NVDA+End reads it). Only a failed save, or a
save with no audio to write, opens a message box.

### 4.1 What is not as in TechnoBeach's, and why

- **The window is a dialog from a resource**, not a window class with the
  controls created in code. Tab order, Alt keys, the default button, scaling
  with the screen's DPI, and putting the focus back on the same control when
  a dialog closes or the window is returned to are then Windows' own. An
  ordinary window has to do the last of those for itself, and TechnoBeach's
  has no code for it.
- **The Tab subclass is not needed.** TechnoBeach had to subclass its text
  box, because a multi-line edit in an ordinary window keeps Tab for itself:
  a keyboard trap. In a dialog it lets go. The test checks that it does.
- **Speak is never disabled.** TechnoBeach's Preview is disabled while it
  speaks, with the focus on it; a disabled control cannot hold the focus, so a
  keyboard user is left nowhere. Here pressing Speak again starts again.
- **Speech can be stopped**, with Escape from anywhere in the window. In
  TechnoBeach's, Escape closes the window.
- **No worker thread.** 45000 characters, 47 minutes of speech, took 1.4
  seconds to render, so the GUI renders first and then plays from memory with
  `PlaySound`, asynchronously. Everything happens on one thread, which the
  engine requires anyway.
- **A number typed out of range** is brought into range in the box, and the
  status bar says so, where TechnoBeach's quietly uses another value.

### 4.2 Text and numbers

The engine takes 7-bit ASCII. The mapping (accents dropped, curly quotes and
dashes made plain, anything else a blank) is written twice, in
`stspeech_gui.cpp` and in `python/stspeech_api.py`, and so is numbers as words
(`src/stspeech_numbers.c` and `python/stspeech_numbers.py`). The add-on was
already tested with the Python ones, so they were left alone; the checks in
6.2 and 6.3 hold each pair together.

## 5. The NVDA add-on

`nvda/`, built by `tools/build_addon.py` into
`dist/stspeechAtari-0.1.1.nvda-addon` (about 80 KB). 64-bit NVDA 2026.1 and
later; nothing 32-bit is built (head `CLAUDE.md`). The add-on and driver are
named `stspeechAtari` so that it can be installed beside TechnoBeach's
`stspeech` add-on without either replacing the other.

The package:

```
manifest.ini
LICENSE.txt                            the repository's MIT licence
doc/en/readme.html                     from nvda/doc/en/readme.md
synthDrivers/stspeechAtari/__init__.py the driver
synthDrivers/stspeechAtari/stspeech_api.py      from python/
synthDrivers/stspeechAtari/stspeech_numbers.py  from python/
synthDrivers/stspeechAtari/stspeech_api.dll     x64, imports only KERNEL32
```

The driver loads its two Python companions by path under private module names,
so they cannot meet another add-on's module of the same name in
`sys.modules`.

### 5.1 Settings

| NVDA setting | Default | 0 | 50 | 100 |
|---|---|---|---|---|
| Rate | 50 | 0.5× | 1.0 | 3.0× |
| Pitch | 50 | 0.5× (an octave down) | 1.0 | 2.0× |
| Inflection | 50 | 0 (monotone) | 1.0 | 2.0 |
| Volume | 100 | 0 | 0.5 | 1.0 |
| Read numbers as words | **on** | | | |

Read numbers as words is on in the add-on and off in the GUI. The GUI is
for hearing the original, which reads "1986" as "one nine eight six". The
add-on is for everyday reading, and there the head directory counts a number
read digit by digit as a defect (`CLAUDE.md` §3; `TASKS.md` records the same
fault in AmigaNarrator, where "1,000" reads as "one, zero"). The switch only
changes the words handed to the engine (`python/stspeech_numbers.py`: free-
standing numbers only, so "520ST", "1st" and "10th" still reach the rules
written for them), never how they are said. With it off the add-on speaks
numbers exactly as the original.

The curves are geometric (rate is 0.5 · 2^(r/50) below 50 and 3^((r−50)/50)
above; pitch is 2^((p−50)/50)) so every step sounds about the same size. At
the defaults every factor is exactly 1.0 and the add-on speaks the original
(numbers aside, as above).

NVDA's own `VolumeSetting()` declares a default of 50 (read from NVDA
2026.3.3's `synthDriverHandler` bytecode: `NumericDriverSetting`'s default is
50 and `VolumeSetting` passes none). That would halve the original's level on
a fresh install, so the driver declares the same setting with a default of
100.

### 5.2 How it speaks

The structure is that of the author's klattschNative add-on, which was
written from NVDA 2026.1's documented driver interface: `speak()` and
`cancel()` only queue and return; one worker thread renders 40 ms blocks and
feeds them to `nvwave.WavePlayer`, holding each block back one so that an index
mark with no audio of its own can ride on the block before it and be reported
from that block's `onDone`; `cancel()` bumps a generation number, which the
worker checks between blocks, and stops the player; an utterance that fails
still reports its index marks, or say-all would wait forever; and
`synthDoneSpeaking` comes once, when nothing more is queued and the audio has
played out.

Commands: `IndexCommand`, `BreakCommand` (silence of that length),
`CharacterModeCommand`, and `PitchCommand`, `RateCommand` and
`VolumeCommand`, which set the value for what follows from the command's
`newValue`. NVDA's prosody commands are absolute: it raises the pitch for a
capital with `PitchCommand(offset=30)` and closes with a bare `PitchCommand()`
whose value is the base setting again. TechnoBeach found the hard way that a
driver which ignores the closing half stays raised for the rest of the
session (its `test_prosody.py`); here the closing half is just another value,
and `tools/test_driver.py` checks the text after a capital is byte-identical
to text at base pitch.

Spelling: the 1986 rules already say a lone letter by its name ("b" is
BIY2, "z" is ZEH1D) except "a", which is the article AE1. In character mode
the driver sends "A." for it, which rule `A00` says as EY1.

Text is passed to the engine as 7-bit ASCII (`stspeech_api.encode`): accents
are stripped, curly quotes and dashes become their ASCII forms, anything else
becomes a blank. The rules then say what they say; there is no dictionary.
Inline commands are never parsed from text: the library has none, unlike
TechnoBeach's engine, whose `%n` and `!n` the TechnoBeach driver has to switch
off so that a URL with `%20` in it does not change the voice.

## 6. How it was checked

On 2026-12-18, and again after the changes of 2026-12-20, on Windows 11 with
Visual Studio 2026 (MSVC, generator "Visual Studio 18 2026"), x64 Release,
CMake 4.4.4, Python 3.13.17, comtypes 1.5.0, Markdown 3.11.4 and NVDA
2026.3.3rc1 installed. (wxPython 4.4.0 and PyInstaller 6.22.3 were used for the
first GUI only.)

### 6.1 The program did not change (2026-12-18)

Before anything was edited, the unmodified `stspeech.exe` was built and run
with `-W` (SDL's dummy audio driver, so nothing was played) on nine lines:
"Hello world.", "why", "why.", "why?", a pangram with a comma and "large",
digits and symbols with "&" and "5:30", "kindle gem age magic vase trouser",
"x]y]z", and a two-clause sentence. After the `render.c` and `phonemes.c`
changes the program was rebuilt and run again: **9 of 9 WAV files identical**,
byte for byte.

### 6.2 The library is the program

`tools/test_api.py` runs the program with `-W` on fifteen lines (the nine
above plus "Is it a 520ST or a 1040ST?", "a", "Mr. Smith's dog", a quoted line,
`<` and `>` markers, and a line of symbols) and renders the same lines through
the library at its defaults. **All fifteen are byte-identical**, and the
library's phoneme text equals what the program prints for each. (The WAV
header is compared with `stspeech.exe`'s quirk reproduced: it stores data +
44 in the RIFF size where the standard says data + 36, and `render.c` keeps
that. `wav_bytes(original_header=True)` does the same; the GUI writes the
standard value.)

Then, without a reference: index marks come back in order at the right sample
positions and do not change the audio; long text is cut as described in 3.2;
rate changes the length by the factor and pitch does not; inflection 0 changes
the melody; each line keeps the settings it was queued with; volume 0 is
silence of the same length; cancel empties the queue; speaking a line's
phonemes is speaking the line; an unspeakable phoneme line is 512 bytes of
silence.

Added 2026-12-20: `st_api_expand_numbers` writes numbers out exactly as the
Python version does on 49 chosen inputs and 20000 random ones, and does not
overrun a short buffer.

### 6.3 The GUI

`tools/test_gui_native.py` (2026-12-20) tests the executable itself. It runs
it on a desktop of its own, so nothing appears on the screen, the focus is not
taken and a running NVDA says nothing, and it sets the volume to 0 before
anything is spoken.

- **Audio.** `stspeech_gui.exe --selftest` writes what Speak would play,
  through the same code. Eight cases are byte-identical to the library: the
  defaults, a 444-character paragraph, two with every setting moved, numbers
  with and without words, phoneme input, and text with accents, curly quotes,
  an emoji and a Chinese character.
- **Names.** Windows is asked through MSAA, as a screen reader asks, for the
  name and role of each of the 12 controls that take the focus. All are as in
  section 4. The 15 Alt keys, menu bar included, are all different.
- **Keyboard.** Posted key presses go through the program's own message loop.
  Tab visits all 12 in order and comes back round, Shift+Tab the same
  backwards (with Shift down in the thread's key state, so it is really
  Shift+Tab), and the arrow keys move Rate.
- **Actions.** Ctrl+0, F5, Escape, Enter on Speak, Ctrl+P, Ctrl+A, speaking an
  empty box, a rate of 999, and Ctrl+S through the real Save dialog, whose
  file is the library's audio. After Escape the window is still open; while
  speaking, Speak keeps the focus; after the Save dialog the focus is back
  where it was.

The layout was also looked at once, in a picture of the window at the
author's screen scaling: nothing is cut off and nothing overlaps.

### 6.4 The add-on

`tools/test_driver.py` loads NVDA 2026.3.3's real `speech.commands`, `config`
and `autoSettingsUtils` out of the installed NVDA's `library.zip`. The real
`synthDriverHandler` imports most of NVDA (it reaches `NVDAHelper`'s native
DLL), so its `SynthDriver` is stood in for by a class that declares Rate,
Pitch, Inflection and Volume settings exactly as NVDA 2026.3.3's bytecode
does; the player keeps the PCM; the log prints. It checks: `check()` passes;
the player is 44100 Hz 16-bit mono; the declared defaults (50, 50, 50, 100,
off) are exactly 1.0 in the library; NVDA's defaults speak the original byte
for byte; index marks 1, 2, 3 arrive in order and `synthDoneSpeaking` once;
NVDA's capital commands ask for 80 then 50 and the text after the capital is
at base pitch, also in the next utterance; rate 100 is 2.93× and rate 0 is
0.50×; pitch, inflection, volume and numbers-as-words match the library,
and numbers-as-words is on by default and off gives the original's digits;
spelled "a" is EY; a 100 ms break is 4410 samples; cancel in the middle of a
long utterance stops it (3528 of 1124216 bytes had gone out) and the next
utterance is clean.

`tools/build_addon.py` runs that test again against the driver unpacked from
the finished `.nvda-addon`, so the package is what was tested. It then
runs 6.3 on a copy of `stspeech_gui.exe` in an empty folder, and only after
that puts the program in `dist/`.

### 6.5 In use, and not yet checked

- **The add-on works in NVDA, by the author's report of 2026-12-20:** "It
  works." That was 0.1.1, installed the same day; its DLL is the one of the
  final build, by SHA-256, and NVDA's log shows the driver loaded. The report
  does not go into details and does not name the GUI, so how say-all, the
  settings ring, spelling and capitals do one by one is not recorded.
- Add-on 0.1.0 had been installed in the same NVDA since 2026-12-18. An
  earlier version of this document said it never had been; the installed files
  and NVDA's configuration showed otherwise.
- `lastTestedNVDAVersion` is 2026.3.3 because that is the NVDA whose modules
  the driver was tested against, in-process.
- **No listening to the rate, pitch and inflection curves is recorded.** They
  are measured (lengths, periods), not tuned by ear.
- Whether the GUI works with a screen reader other than through the names,
  roles and focus that 6.3 checks.
- `src/stspeech_numbers.c` compiles without warnings under gcc on Debian;
  nothing else here has been built or run on Linux or macOS. The library is portable C17 and CMake
  builds it there, but note that `convert` writes its terminators as
  `*(long *)` over a 4-byte `PPL`. That is 4 bytes on Windows (LLP64) and 8
  on 64-bit Linux and macOS, where it also writes -1 over the entry after
  the terminator. That looks harmless but has not been checked, and it is in
  the transcription, not in this work.

## 7. Building

```
cmake -B build/x64 -A x64
cmake --build build/x64 --config Release
python tools/test_api.py
python tools/test_gui_native.py        # needs comtypes
python -I tools/test_driver.py
build/x64/Release/stspeech_gui.exe
```

or, for both products in `dist/`, from a clean build with every check:

```
python tools/build_addon.py
```

It prints the SHA-256 of each product. `dist/` then holds:

| File | What it is |
|---|---|
| `stspeechAtari-<version>.nvda-addon` | The add-on |
| `stspeech_gui.exe` | The GUI |
| `stspeech_gui_guide.html` | Its user guide, from `docs/gui-guide.md` |
| `LICENSE.txt` | The MIT licence, which has to go with the GUI |

Nothing in `dist/` or `build/` is committed.

**Pushing to GitHub.** Ben Baker's workflow, `.github/workflows/build.yml`,
runs on a push to `main` and publishes a release with the tag `v1.0.0`. In this
fork Actions have never been switched on, so nothing has run and there are no
releases. If someone switches them on, the next push to `main` publishes the
command line program, and with it the library and, in the Windows archive, the
GUI, because all three have an install rule. The add-on would not be in it.
That should be a decision, not a side effect.

## 8. Problems met on the way, and what solved them

Written down because each one would cost the next person the same time.

| Problem | Cause | What was done |
|---|---|---|
| Consonants came and went at high rates | The first way of changing the rate dropped whole frames, and a stop's burst is one frame | Phoneme lengths are scaled instead: section 3.3 |
| The library did not export `st_api_expand_numbers` | `STSPEECH_API_BUILD` was defined inside `stspeech_api.c`, so a second source file did not see it | It is defined on the library's target in `CMakeLists.txt` |
| The C engine sources suddenly gave many warnings | `/W4`, meant for the GUI's C++ file, was set on the target; the Visual Studio generator gives that to every file | It is set on the one file |
| In the click study, the first "fixed" renders equalled the unfixed ones | The script's replacement text had LF line ends and the checked-out source CRLF, so nothing was replaced and nothing said so | `tools/measure_clicks.py` was corrected and the numbers taken again. Any script that patches source should fail when it finds nothing to replace |
| The fork's CRLF and LF | Git stores LF and checks out CRLF on Windows (`core.autocrlf`) | Leave it; keep each file's line ends when editing by script |
| NVDA would have played the voice at half volume | `VolumeSetting()` defaults to 50 | The driver declares its own volume setting, default 100: section 5.1 |
| The linker warns LNK4098 (`MSVCRT` conflicts) for the command line program | Not looked into. Probably the bundled SDL2 and the program are built for different C runtimes. It is only that program, not the library or the GUI | Left as it is: the program builds, and its output is what `test_api.py` compares with |
| `<` was documented as shortening a phoneme | A mistake of ours, here and in a comment in `stspeech_api.c`. `setlength` adds half for bit 7, which is `<`, and halves for bit 6, `>` | Corrected 2026-12-20, after measuring `AA` at 11 frames, `AA<` at 17 and `AA>` at 6. No code was wrong |

## 9. Credits

The synthesiser is A.D. Beveridge and M.N. Day's (1986). The C port is Ben
Baker's, from Andy Gaunt's svnSpeech, Stefan Stenzel's Windows adaption and
Earx's reverse engineering; see the README for the whole story and for the
program's unusual legal position. The library interface, GUI and add-on are
dengopaiv's, written with Claude.
