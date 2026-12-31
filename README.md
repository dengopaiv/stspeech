# stspeech

A portable C port of the 1986 Atari ST speech synthesiser by A.D. Beveridge and
M.N. Day, reproducing the output of `stspeech.exe` sample for sample.

```
MC68000/AY-3-8910 SPEECH SYNTHERSIZER V:2.0
Copyright 1986 A.D.BEVERIDGE & M.N.DAY
ALL RIGHTS RESERVED.
```

Type a line of English, hear it spoken.

---

## History

**The Atari ST original (1986).** `STSPEECH.TOS`, a text-to-speech program for
the Atari ST by A.D. Beveridge and M.N. Day (`.TOS` being the ST's extension
for a text-mode executable). It converts English to phonemes by rule, expands
those into per-frame synthesiser parameters, and plays them on the machine's
AY-3-8910 sound chip: an MFP timer interrupt steps three wavetable oscillators,
sums them, and writes the result to the PSG's volume registers.

It was never officially released. It found its way out anyway and was used
as-is by a number of musicians, which its author later said he found quite
amusing.

Two disassemblies of it sit in `original/`. `STSPEECH.s` is a full Ghidra
listing of the clean binary, carrying the author's own symbol names — `speak`,
`convword`, `ophiss`, `typetab` — because the linker left the symbol table in.
`STSPEECH_earx.s` is an older, partly hand-written disassembly; it is where the
`L00xx` labels quoted throughout the C come from, so both are worth having.

That older file is worth a closer look, because it is not all machine output.
`STSPEECH_earx.s` is a hybrid, and the formatting shows the seam plainly: most
of it is disassembler output — uppercase mnemonics, two-space indent, `L00xx`
labels — but the sound routines are hand-written assembly spliced in over the
top, in lowercase with tab indentation, real names like `ophiss:` and
`opwaves:`, commented-out experiments, and the notes of somebody who had
understood the thing: `; mix 3 formants (waves)..`, `; d0.b=sample (signed)`,
and, on catching one routine quietly reaching into another's state,
`; arghl! this sets ophiss parameters!`

Those names and comments are the ones that flowed into the C, and they are still
recognisable in it. The binary the disassembly came from carries a patched-in
`hacked by earx 2006` banner — and patching a binary needs exactly this sort of
reassemblable source — so the hand-written half is most likely the work of
**Earx** of atari-forum, whose "C pseudo 68k instructions variant hack" Andy
Gaunt names as one of the three variants he worked from. Attributing the whole
file to him would be going further than the evidence does.

**`stspeech.exe` (Win32).** Stefan Stenzel produced the first Win32 version,
using Neill Corlett's Starscream 680x0 emulation library:

```
Atari Speech Synthesizer for Windows
Synthesizer by A.D.Beveridge & M.N.Day
Starscream 680x0 emulation library by Neill Corlett
 (corlett@elwha.nrrc.ncsu.edu)
Windows Adaption by Stefan Stenzel Stefan@Stenzel.com
```

It is an authentic rendition rather than a rewrite: the original 68000 code is
carried over untouched and actually executed. The binary embeds a 16KB 68000
program image, byte-swaps it into a 128KB address space, and for each input
line runs the processor for ten million cycles under Starscream. It then reads
back two things the ST code left in memory: the phoneme string, and the
finished speech list. Everything linguistic — the pronunciation rules, the
phoneme table, the length and pitch passes — is the 1986 program doing the
work.

Stefan appears to have come at it from both ends. A.D. Beveridge recalls that
Stefan had partly reverse engineered the program and released something before
the two of them were ever in contact; afterwards, Beveridge granted him the
original 68000 assembly source. That grant is the one thing in this story that
never travelled any further — Stefan was careful to say he could pass on his C
but not the assembly, which had been given to him personally.

Which is worth pausing on, because it means **no part of this project has ever
seen the original source.** Everything here is reconstructed from a disassembly
of the binary and from C derived from it, and then checked against the sound
`stspeech.exe` makes.

**The source that survived (2005).** Having written `DSSpeech`, a Nintendo DS
port, [Ben Baker](https://github.com/benbaker76) had become the person people
wrote to when they wanted the source. In 2005 he went to the ultimate source and
contacted Stefan Stenzel, who generously sent over what he had.

It was not the source to the released Win32 port. Stefan could never find that
again, and he was careful to say he could pass on his C but not the original
68000 assembly, which the author of stspeech had granted him personally. What
survived was a later branch he had been working on, and his letter explains
what he had changed and why:

> Bad thing is that I skipped the prosody stuff, that is the melody of speech,
> because my main goal was to use it as a kind of vocoder, where you could
> load a sample and let it talk a given phrase.

A different goal, and a reasonable one — but prosody is most of what makes the
ST sound like the ST. That history is still legible in the code: `textrules.def`
carries a rule annotated `// new rule ?` that the ST never had, and another
marked `// This one could be better` where the original's behaviour was replaced
with something more pleasant to listen to. Alongside the deliberate changes sit
a handful of ordinary transcription slips of the kind any unfinished work in
progress accumulates. Every one of them is a small step away from 1986.

**Andy Gaunt's port (`svnSpeech`).** Andy took Stefan's C and did the thing that
turned out to matter: he went back to the machine. The English-to-phoneme half
he kept, but from `BuildListSt` onward he worked from the Atari ST 68000
disassembly, using a combination of tools and, in his words, "staring at code".
That is the direct ancestor of this project — `Speech.sln`, the raw sample
written to `DATA\16bit-signed-40k.raw`, and `sox.exe` playing it back.

He also left a to-do list, and it is worth recording that it is now finished:
move from C++ to C, expand the buffer limits, chase a crash in phoneme mode, and
remove the VHDL-derived YM2149 emulation — where he noted "the only issue left
is to emulate the noise". As it turns out, that problem dissolves rather than
gets solved: `stspeech.exe` never emulated the noise generator at all.

**This project.** A transcription of that 68000 program into portable C that
restores the original Atari ST behaviour and its authentic sound. The
improvements have been unwound and every divergence checked back against three
things: the disassembly, `stspeech.exe`, and — decisively, once a copy turned up
— the rule tables read straight out of `STSPEECH.TOS` itself. That last one
settled questions the other two could only argue about, including a rule that
had been silently mispronouncing "kindle" and the discovery that `stspeech.exe`
is not a perfect stand-in for the Atari. No emulator, no 68000 image — just C.

`STSPEECH.TOS` itself sits in `original/` alongside the disassembly, so the
tables can be checked against it directly rather than taken on trust.

### What about the prosody?

Stefan skipped it; this project has it. Because Andy took everything from
`BuildListSt` onward from the disassembly rather than from Stefan's C, the
prosody came back in by the back door — it lives entirely in that half:

| Routine | Label | Role |
|---|---|---|
| `ApplyHissAndPitch` | `L008C` | the pitch contour, drifting one step back towards the resting period each frame |
| `WriteFixedPitch` | `L0096` | a stressed phoneme such as `AY2` holds a single pitch |
| `ShapePitchBeforeMark` | `L0098` | the melody into a mark: rising for `.`, falling for `?` |

Two of those three were mis-transcribed and are fixed here — `L0096` was not
carrying its pitch forward into the phonemes that follow, and `L0098` was wrong
in several places at once. So the melody was present but damaged, and is now
verified against the 68000.

You can hear it: `why`, `why.` and `why?` produce three different waveforms, and
all three are byte-identical to `stspeech.exe`.

Nothing else is missing, and the byte comparison is what proves it rather than
inspection — `stspeech.exe` runs the authentic 68000 code, so anything absent
here would show up as a difference in the audio. (The dictionary work Stefan
mentions in the same letter, converting cmudict to a binary form, belonged to a
different project of his and was never part of stspeech.)

---

## The interesting part: `stspeech.exe` does not emulate the sound chip

The 68000 side is authentic, but the audio back-end is not, and that is the
thing that makes matching it possible — and easy to get wrong.

Having recovered the speech list from the emulated 68000, `stspeech.exe` throws
the AY-3-8910 away. Instead of emulating the PSG and the MFP timer, it renders
the list directly with a small software formant synthesiser at 44100Hz: three
sine oscillators for the formants, plus a filtered noise source for the hiss.

So a cycle-accurate PSG emulation — which is the *more* faithful model of real
Atari ST hardware — will never sound like `stspeech.exe`. `render.c` is a port
of that formant synthesiser, and its quirks are all load-bearing:

- Every frame restarts the three oscillator phases at zero. That discontinuity
  is the glottal pulse, and it is why the speech has a pitch at all.
- The last four samples of each frame are scaled by 0.8, 0.6, 0.4, 0.2, taking
  the edge off the click the next frame's restart would make.
- Float-to-int conversion truncates towards zero and keeps the low 16 bits, so
  loud frames wrap rather than clip.
- The noise source is a plain `x *= 3` sequence seeded with `0x1234567`, not
  the PSG's 17-bit LFSR.
- 256 samples of silence are appended after the last frame.

The original renders the whole utterance into a fixed 860KB buffer and hands
that to `PlaySound` with `SND_MEMORY`. This port generates the same samples,
but as a pull source: `audio.c` asks `render.c` for the next block from SDL2's
audio callback, one frame at a time. A frame is still produced in one piece,
because the fade above reaches back over samples already written, but a frame
is at most 1530 samples — so an utterance costs a few kilobytes however long
it is, and playback still blocks until the line has been heard.

### Two oscillators

The ST and `stspeech.exe` do not generate their tones the same way, and the
renderer can run either. `ST_SINE_LUT` picks; it defaults to the ST.

|  | Atari ST (`STSPEECH.TOS`) | `stspeech.exe` |
|---|---|---|
| table | 256 entries, signed bytes, 16 banks | 2048 entries, float, one bank |
| amplitude | selects the bank | multiplies the sample |
| phase | 8-bit accumulator | 11-bit, stepping 1.5x as fast |
| summing | three bytes, wrapping at 8 bits | three doubles |
| hiss | the PSG's own noise generator | filtered `x *= 3` sequence |
| output | PSG volume DAC, saturating | truncated to 16 bits, wrapping |

The frame byte the ST uses as a bank number is the same one `stspeech.exe`
uses as a multiplier — `speechlist.c` only ever emits 0..15, which is exactly
how many banks the ST table has. And the 11-bit phase is the 8-bit one with
three bits of headroom: stepping 1.5x per sample at 44100Hz works out at the
ST's replay rate of roughly 8.3kHz, so the top eight bits *are* the ST's
phase. That is how the LUT drops into a 44100Hz renderer at all.

Both tables are lifted straight out of `STSPEECH.TOS` by
`tools/extract_st_tables.py`, which writes `src/stwave.h`:

- **the wave table** at `0x20CA`, 16 banks of 256 signed bytes, peaking at
  0, 2, 5, 8 ... 42. It ends at `0x30CA`, exactly where the code resumes.
- **the DAC table** at `0x32E2`, 256 entries giving the PSG volumes for
  registers 8, 9 and 10. With the tone and noise generators switched off
  (mixer = `0x7F`) those three volumes are simply summed in the analogue
  mixer, which is how a chip with no sample playback plays an 8-bit sample.
  It is not quite linear — three 4-bit logarithmic volumes can only
  approximate a level — and that quantisation is part of the sound.

The gain is calibrated so the two oscillators come out at the same loudness,
within about 2% RMS, so the switch changes the character and not the volume.

#### The hiss

The ST has two replay routines and picks between them per frame on the hiss
level alone. They are the same code bar one detail:

- **`opwaves`** (`0x3140`), used when the hiss level is zero. Mixer `0x7F`,
  so every tone and noise generator is off and all three channels are DAC
  steps. It writes registers 8, 9 and 10.
- **`ophiss`** (`0x3288`), used otherwise. Mixer `0x5F`, enabling the noise
  generator on channel C. It still sums all three wavetable oscillators and
  still indexes the same DAC table, but it writes only registers 8 and 9 —
  `MOVEP.L` without the `MOVEP.W` that follows it in `opwaves`. Register 10
  therefore keeps the frame's hiss level, and channel C plays noise at that
  volume instead of being the DAC's third step.

So the hiss is not a filtered noise source layered on top; it is one of the
three channels being taken away from the DAC and handed to the PSG. The
renderer models it as the hardware does: a 17-bit LFSR with taps at bits 0
and 3, clocked at `2MHz / 16 / period`. The list only ever asks for periods
7 to 26, which puts the hiss between 4.8kHz and 17.9kHz — all under Nyquist
at 44100, so the noise can just run at its real rate. With the tone disabled
the channel puts out its volume while the noise bit is high and nothing while
it is low.

Two details do not come from the ST because they cannot:

- **DC.** The PSG sums its three channels onto one pin and the ST's output is
  AC coupled. A one-pole high pass at about 3.5Hz stands in for that. It also
  saves picking a mid point by hand, which would otherwise differ between the
  two replay routines since the hiss path has a noise floor with a mean of its
  own. It starts each line from the DAC's resting level, so that a line opens
  from silence ([docs/clicks.md](docs/clicks.md)).
- **Clipping.** `stspeech.exe` wraps loud frames, because that is what its
  float-to-int conversion does. The ST cannot: its output is an analogue
  mixer bounded by construction, so the LUT path saturates instead. On normal
  input this engages on roughly three samples in a million.

```sh
cmake -B build -DST_SINE_LUT=OFF   # stspeech.exe's sin() oscillator
```

---

## How it works

```
  text  ──▶ textrules.c  ──▶ phonemes.c ──▶ speechlist.c ──▶ render.c ──▶ audio.c
            English to        phoneme        per-frame        44100Hz      speakers
            phonemes          list           parameters       PCM
```

| Stage | File | What it does |
|---|---|---|
| Text to phonemes | `textrules.c` | 523 context-sensitive rules (`textrules.def`), bucketed by first letter |
| Phoneme list | `phonemes.c` | builds the list, then five passes: substitutions, pitch, joined phonemes, lengths, and lengthening before punctuation |
| Speech list | `speechlist.c` | interpolates formants and amplitudes across phoneme boundaries into 9-byte frames |
| Render | `render.c` | frames to PCM |
| Playback | `audio.c` | streams the render to the sound card through SDL2 |

`phonemes.def` holds the acoustic definition of all 75 phonemes — three formant
frequencies and amplitudes, transition times, and lengths. Both `.def` files are
included twice by the preprocessor: once to number the entries, once to build
the table.

---

## Building

Prebuilt binaries for Windows, Linux and macOS are on the
[releases](../../releases) page, published by the workflow in
`.github/workflows/`. The version comes from `ST_VERSION` in `src/version.h`
and nowhere else: CMake parses it, `-V` prints it, and the workflow tags the
commit with it. Bumping that one line is what cuts a release; pushing main
without touching it moves the tag to the new commit and replaces the binaries
on the existing release. To build it yourself:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

**Visual Studio:** *File ▸ Open ▸ Folder* on the repository. VS reads
`CMakeLists.txt` natively and there is nothing else to set up.

To reproduce `stspeech.exe` instead of the Atari ST — see
[The two originals disagree](#the-two-originals-disagree) for what changes:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DST_MATCH_WIN32_BUILD=ON
```

### SDL2

Playback goes through SDL2, which is the only dependency. CMake uses the SDL2
installed on the machine if it finds one, and otherwise downloads SDL 2.32.10
and links it statically — so a bare checkout builds with no preparation. To
force the second, which is what the release workflow does so the published
binaries need nothing installed alongside them:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DSTSPEECH_BUNDLE_SDL2=ON
```

Building SDL2 from source on Linux still wants the audio headers present, or
SDL comes out with nothing but its dummy driver:

```sh
sudo apt-get install libasound2-dev libpulse-dev libpipewire-0.3-dev
```

Nothing is linked against them — SDL `dlopen`s whichever is there at run
time.

If there is no audio device at all, `stspeech` says so once and carries on, so
`-W` still works on a machine with no sound.

Under WSL, note that `libpulse-dev` is the one that matters: WSLg runs a
PulseAudio server and sets `PULSE_SERVER` for you, but an SDL built without
the header falls through to OSS and fails with `dsp: No such audio device`.

### Cross-compiling a Windows exe

`cmake/mingw-w64.cmake` builds `stspeech.exe` from Linux or WSL:

```sh
sudo apt-get install gcc-mingw-w64-i686        # or -x86-64 for a 64-bit exe
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake \
      -DCMAKE_BUILD_TYPE=Release -DSTSPEECH_BUNDLE_SDL2=ON
cmake --build build-win --parallel
```

It defaults to the 32-bit toolchain, which is the one the distributions
package as `gcc-mingw-w64-i686`; the exe runs on 64-bit Windows too. Pass
`-DMINGW_TARGET=x86_64-w64-mingw32` for a native 64-bit build. SDL2 and
libgcc are linked in, so the exe needs nothing beside it.

Off MSVC the build needs `-fsigned-char`; CMake passes it. The transcription
depends on MSVC's signed plain `char`, and `stplatform.h` fails the build with
a clear message if it is missing.

## Usage

```
stspeech [-V] [-H] [-W]

  -V   credits
  -H   help
  -W   also write the audio to Stspeech.wav
```

Reads a line at a time from stdin; `q` quits.

```sh
$ echo "hello world" | stspeech
/HEHLOW WERLD
```

A line consisting of just `.` toggles between English and raw phoneme input.
That is an addition of this port — `stspeech.exe` has no input modes and simply
speaks the character.

---

## GUI and NVDA add-on

*Added in the fork `dengopaiv/stspeech` (2026-12-18, the native GUI 2026-12-20). The full
account, with how each piece was checked, is
[docs/nvda-and-gui.md](docs/nvda-and-gui.md).*

The engine also builds as a shared library, `stspeech_api`
(`src/stspeech_api.h`): a queue of text, phonemes, pauses and index marks,
rendered in blocks, with rate, pitch, inflection and volume. At their default
of 1.0 the library's audio is byte for byte what `stspeech -W` writes;
`tools/test_api.py` checks that on fifteen lines. Two front ends are built on it:

- **`gui-native/`**, a Windows program, `stspeech_gui.exe`: type English or
  phonemes, speak, stop, see the phonemes, save a WAV. Standard Windows
  controls throughout, for screen readers. One 64-bit file with the engine
  inside, and nothing to install. (The wxPython GUI it replaced is in
  `archive/python-gui/` and is no longer used.)
- **`nvda/`**, an NVDA add-on, `stspeechAtari`, for 64-bit NVDA 2026.1 and
  later. At NVDA's default rate, pitch and inflection it is the original
  voice; only numbers differ, read as words unless that is switched off.

How to use them: [docs/gui-guide.md](docs/gui-guide.md), with a table of the
phonemes and their marks, and
[nvda/doc/en/readme.md](nvda/doc/en/readme.md). What changed when:
[CHANGELOG.md](CHANGELOG.md). What each script in `tools/` needs:
[tools/README.md](tools/README.md).

```sh
cmake -B build/x64 -A x64 && cmake --build build/x64 --config Release
build/x64/Release/stspeech_gui.exe
python tools/build_addon.py     # checks everything; add-on and GUI in dist/
```

Rate is done by scaling the phoneme lengths before the speech list is built,
and pitch by rewriting each frame's period afterwards, so that neither changes
the other and no phoneme ever loses its last frame. Long input is cut into
lines the original could have read, at sentence ends where possible, because
the original abandons a line of more than 256 phonemes. The author runs
add-on 0.1.1 in NVDA and reports that it works (2026-12-20).

What the renderer does about clicks, and the thump at the start of every line
that was found and fixed on the way, is in [docs/clicks.md](docs/clicks.md).

---

## Accuracy

Two references, and the build chooses which one it follows. The default is the
Atari ST; `ST_MATCH_WIN32_BUILD` switches the handful of rules that differ so
the output matches `stspeech.exe` instead.

The numbers below are for that parity build, compared byte for byte against
`stspeech.exe` (both write the same RIFF WAVE image via `-W`). Everything
outside those rules — the phoneme list, the speech list, the renderer, every
sample of audio — is shared by both builds, so the comparison covers the whole
pipeline either way:

- 64 words and 14 sentences — including punctuation, digits, `<` / `>` markers
  and multi-word input — produce **byte-identical** WAV files.
- A 1283-word generated corpus produces **zero** phoneme mismatches.
- Verified for both the CMake build and the MSVC `Release\stspeech.exe`.

Comparing behaviour only gets you so far, so the tables and the arithmetic were
also read straight out of `original/STSPEECH.TOS` and checked against the
source here:

- **The phoneme table matches exactly** — 74 phonemes across 27 fields each,
  every formant frequency, amplitude, transition time and length, with zero
  mismatches. That is the acoustic heart of the synthesiser confirmed against
  the real machine rather than inferred from how it sounds.
- **The rule table matches**, 525 entries, modulo the two rules the two
  originals disagree about.
- **`TYPETAB` matches exactly**, all 96 bytes. Getting the last one back took
  some doing: `]` carries `specbit` on the ST but was cleared in the C, noted
  as a workaround by Stefan for a crash with `]`. The crash was real and still
  reproducible — but it was `ShapePitchBeforeMark` running off the front of the
  phoneme list, which `]` only made easier to reach. With that fixed the ST's
  value is restored, and it turns out to matter: `]` is punctuation, so it
  separates words. `x]y]z` is "EKS WAY ZED" on the ST and collapses to one
  nonsense word without it. (The parity build keeps Stefan's value, since the
  68000 image in `stspeech.exe` was patched the same way.)
- **The routines disassemble to the same logic**, checked instruction by
  instruction against a full Ghidra listing of the binary
  (`original/STSPEECH.s`).
  `L00B3` is `addi.w #$10,d7 / lsr.w #$5,d7`; `L00B4` is `3*x` byte-wise,
  `subi.b #$59`, clamp at zero, `lsr.b #$2`. The three routines that were hard
  to get right all check out:

  | Routine | Address | The subtle part, confirmed |
  |---|---|---|
  | `RampFrequency` `L00A2` | `$1FC4` | `TST.L D3` after `DIVS` with **no** `EXT.L`, so the branch really is testing the remainder; and the min/max comparisons go the way round the C now has them |
  | `RampAmplitude` `L00A9` | `$1FFE` | the same shape but **with** `EXT.L D3` after the `DIVS`, which clears the remainder — which is exactly why this one tests the quotient and its neighbour does not |
  | `ShapePitchBeforeMark` `L0098` | `$1EA8` | `-20` start, byte-wide accumulation, `$880`/`$8C4` for `.` and `?`, the logical `lsr.b` halving, `muls #-9`, and `BLE` rather than `BLT` so the final frame is included |

  The binary has no bounds check on that last backward walk; it relies on the
  `$FFFFFFFF` in front of `BUFFER`, which is what the added guard stands in
  for.

Working outwards from there, the rest of the transcription has been read
against the disassembly too:

| Routine | Address | Result |
|---|---|---|
| `WriteTransition` `L00A1` | `$1F04` | exact — and it pins down every `GLOBALSVARS` offset |
| `ScaleByProportion` `L00B0` | `$204C` | exact, including the arithmetic `asr.w` |
| `ApplyHissAndPitch` `L008C` | `$1E12` | exact, both passes |
| `WriteFixedPitch` `L0096` | `$1E88` | exact — the rate is read as an *unsigned* byte, and the routine returns by branching to the `ppl++` at the bottom of the caller's loop, which is what leaves the new pitch in place for the phonemes that follow |
| `convword` + contexts | `$1AE` | structurally exact |
| `schkspec` `endings` | `$3B0` | exact: ING, ER, ES, ED, ELY, EFUL, and a bare `E` falls through to `moveq #0` — a failure |

Two places where the C is not a literal transcription but is provably
equivalent, both now noted in the source:

- `convword` walks a bucket by count; the ST just runs on into whatever
  follows. Since every bucket ends with a catch-all rule that always matches,
  the run-on never happens.
- `schkspec` tests the H digraph before the character class, where the ST does
  it the other way round and so reports a different number of characters
  consumed for "CH". No rule in `textrules.def` has `Cgj` or `Djl` anywhere but
  last in a right context, so that count is never read.

That exercise also turned up a fault of this port's own: `ShapePitchBeforeMark`
walked backwards off the front of the phoneme list. The ST is saved by the
`$FFFFFFFF` in front of `BUFFER`; here the start of the list has to be tested
for, as it already was in `dotrans` and `tweaklength`. A punctuation mark early
enough in a line would read whatever happened to precede the array.

Getting there meant unwinding nine places where the surviving source had drifted
from the 68000 — some of them Stefan's deliberate improvements, others the sort
of slip that creeps into a transcription. Most were subtle enough to survive
casual listening, which is presumably how they lasted:

- `RampFrequency` (`L00A2`) had its min/max comparisons inverted, and its
  direction test has to follow 68000 `DIVS` semantics — the instruction leaves
  the remainder in the high word of the destination, so the sign test is really
  testing the *remainder*, not the quotient.
- The pitch value set by a stressed phoneme (`L0096`) has to survive into the
  phonemes that follow it.
- `ShapePitchBeforeMark` (`L0098`), the melody into a full stop or question
  mark, was wrong in several places at once: the backward walk that measures
  how far the contour reaches, the byte-wide arithmetic, the halved span for
  anything that is not `.` or `?`, and a loop bound that has to include the
  final frame.
- `dotrans`'s L/R rule was mis-parenthesised and had its "next is a vowel" test
  inverted, so word-initial L became dark L.
- `tweaklength` was a complete no-op — a misplaced `break` killed its backward
  scan.
- `convert` must not strip blanks: a leading space becomes a zero-length
  `pho_space` entry, and *that* is what seeds the opening transition.
- `convstring` converted word by word inside a padded buffer, injecting spaces
  the ST never emits.
- The `endings` wildcard must reject a bare `E` — accepting one turns "seven"
  into SIY2VEHN instead of SEHVEHN.
- Six rules in `textrules.def` disagreed with one original or the other (see
  below). One of those, `I04`, was live in the C but dead in *both* originals,
  which had "kindle" coming out KIH1NDUL instead of KAY1NDUL.

### The two originals disagree

They really do, and audibly. `STSPEECH.EXE` is not a perfect stand-in for the
Atari ST, which only became provable once the original `STSPEECH.TOS` could be
put next to it.

Decoded straight out of the ST binary, the rule table is 525 entries and
completely clean. The same table inside `stspeech.exe` is damaged: six rules
have had a field overwritten, which — because each field is read until its
end-marker byte — makes the rule unmatchable and swallows the one after it.

What overwrote them is the interesting part. The stray text reads `COM`,
`KOHM`, `ONE`, `OWN`, `ohver`, `vase`: word and pronunciation pairs, sitting on
top of a pronunciation-by-rule table. Stefan mentions in the same letter that
for another project he had converted cmudict to a binary form and consulted it
before falling back on the rules. This looks like that work landing where it
should not have.

Two of the six change what you hear:

| Rule | Atari ST | `stspeech.exe` |
|---|---|---|
| `G08` | soft G: "gem" JEHM, "age" EY2J, "large" LAA1RJ, "magic" MAEJIHK | all hard G |
| `A10` | "vase" VARZ | VEY2S |

`G08` is the significant one — it governs every soft G in English. The others
either lose nothing audible or are covered by a neighbouring rule.

Two more rules are dead in **both** originals, and that turns out not to be
damage at all: `A41` and `I04` are malformed in `STSPEECH.TOS` itself. `A41`'s
right context is missing its end-marker bit and `I04`'s text field ends with a
stray `$01`, so neither could ever match on real hardware. They stay disabled,
and "kindle" is KAY1NDUL exactly as the ST has it.

The last two differences were the improved branch rather than either original:
`I3a` (marked "new rule ?") is in neither and has been removed, and `O29`
matches `OUSE` rather than `OUS` with a right context of `E`.

That last one is a good illustration of the tradeoff, and of what the improved
branch was for. Matching `OUSE` consumes all four letters, so "trouser" comes
out TRAWSR instead of TRAWSER. Stefan spotted that, commented the rule out and
wrote a better sounding replacement — his notes are still in `textrules.def`
where he left them. He was right about the sound. He was also, unavoidably,
moving away from the machine. The original form is restored here and his
reasoning kept alongside it.

### 32-bit builds and x87 excess precision

`render.c` is only sample exact if a `double` behaves like a `double`. On
32-bit x86 the x87 registers are 80 bits wide, and GCC's default for a
`-std=gnu*` dialect is `-fexcess-precision=fast`, which lets it hold the
oscillator phase in a register at extended precision rather than rounding it
at every step. The sine table then drifts a fraction of an ulp and the odd
sample lands one LSB out — 13 of 45472 on "Hello world.", which is inaudible
but not exact.

CMake passes `-fexcess-precision=standard` to fix it. This costs nothing on
any other target: x86-64, ARM and anything else with SSE or NEON has no excess
precision to discard, and the generated code is byte for byte the same.

Worth knowing if you build this some other way — a 32-bit build is where the
project's exactness claims are easiest to lose without noticing.

### Known limitation

Input long enough to need more than ~1024 frames (about 11 seconds of speech)
diverges. That is the point where the original overflows its fixed `SPCHBUFF`
into its own variables; the resulting corruption is not something worth
reproducing. Everything below that boundary matches exactly.

---

## Layout

```
src/main.c                 command line front end
src/speech.c/.h            pipeline driver
src/textrules.c/.h/.def    English text -> phoneme text
src/phonemes.c/.h/.def     phoneme text -> phoneme list, and the passes over it
src/speechlist.c/.h        phoneme list -> speech list
src/render.c/.h            speech list -> PCM, a frame at a time
src/stwave.h               ST wave and DAC tables (generated, see tools/)
src/version.h              ST_VERSION, which the release workflow tags with
src/audio.c/.h             SDL2 playback
src/sttypes.h              PPL, PHONEME and SpeakBuff layouts
src/stplatform.h           compiler shims
.github/workflows/         CI, and the release binaries
original/STSPEECH.TOS      the Atari ST binary itself
original/STSPEECH.s        Ghidra listing of it, with the author's symbols
original/STSPEECH_earx.s   older hand-annotated disassembly (Earx-patched copy)
stspeech/                  stspeech.exe and its decompile, the output reference
tools/ghidra/              scripts that regenerate original/STSPEECH.s
tools/extract_st_tables.py lifts src/stwave.h out of STSPEECH.TOS
src/stspeech_api.c/.h      the engine as a library, for gui-native/ and nvda/
src/stspeech_numbers.c     optional numbers-as-words, for the GUI
gui-native/                the Windows GUI, C++ and a dialog resource
python/                    ctypes binding and numbers-as-words, for nvda/
nvda/                      the NVDA add-on's driver, manifest and readme
tools/test_*.py            library, GUI and add-on checks
tools/build_addon.py       clean build, checks, the .nvda-addon and GUI exe
tools/measure_clicks.py    the numbers in docs/clicks.md
docs/nvda-and-gui.md       how all of that works and was checked
docs/gui-guide.md          how to use the GUI; the phonemes
docs/clicks.md             clicks, here and in TechnoBeach
archive/python-gui/        the retired wxPython GUI
CHANGELOG.md               what changed in the fork's add-on, GUI and library
```

Nothing under `original/` or `stspeech/` is compiled. They are the two
references the port is checked against: the disassembly says what the code
should *do*, and `stspeech.exe` says what it should *sound like*.

### Reading the transcription

The code keeps the original's structure so the two can be read side by side.
Functions name the assembly label they came from:

```c
/* L00B3: formant frequency -> oscillator step, rounded. */
static UINT16 FreqToStep(UINT16 freq)
```

Field offsets in `sttypes.h` are load-bearing — `render.c` walks `SpeakBuff` as
a raw 9-byte record, and `speechlist.c` indexes the scratch struct the way the
assembler addresses it. Several routines depend on 68000 details that are easy
to lose in translation: byte-wide arithmetic that wraps, `DIVS` leaving its
remainder in the high word, and signed byte comparisons. Those are commented
individually. Changing them changes the audio.

The AY-3-8910 emulation that drove earlier versions of this port has been
removed. It is a good model of real ST hardware and worth keeping for that
reason, but it is not what `stspeech.exe` sounds like, and it was already
disabled.

---

## Provenance

Worth stating plainly, because the situation is unusual.

The Atari ST program was never officially released by its authors. Asked about
a release of work derived from it, A.D. Beveridge explained that he was not in
a position to give permission, because he does not own the code: he and M.N. Day
sold it in 1986, and the copyright message naming them predates that sale. He
was equally clear that he was not objecting, and that what anyone develops or
releases is their own business rather than his to approve.

He also asked not to be sent any code, having since written his own 68000,
Windows and Arduino implementations of similar speech synthesis, and not wanting
any confusion about where those came from. That request is worth honouring.

So no permission has been granted here, and none has been refused. This is a
preservation effort for a program that was never released, whose rights passed
to a buyer in 1986. If you are the current rights holder and would like this
taken down, please get in touch.

## Credits

- **A.D. Beveridge and M.N. Day** — the synthesiser, 1986.
- **Earx** — reverse engineering the ST binary in 2006; the annotated,
  hand-written sound routines in `original/STSPEECH_earx.s` are almost certainly his,
  and they are what made that half legible to everyone who came after.
- **Neill Corlett** — the Starscream 680x0 emulation library used by
  `stspeech.exe`.
- **Stefan Stenzel** — the Win32 adaption and its formant renderer, which this
  port reproduces, and for generously sharing what source he still had in 2005.
- **Andy Gaunt** — `svnSpeech`, the C port this project grew from, and for
  going back to the 68000 disassembly for the half that mattered most.
- **[Ben Baker](https://github.com/benbaker76)** — `DSSpeech`, tracking the
  source down, and this restoration.
- **dengopaiv** — the library interface, the GUI and the NVDA add-on
  (2026-12, in this fork), written with Claude.
