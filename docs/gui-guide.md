# STSPEECH for Windows: user guide

`stspeech_gui.exe` speaks English with the 1986 Atari ST synthesiser by
A.D. Beveridge and M.N. Day, as Ben Baker's C port runs it. Type a line, hear
it, see the phonemes it was turned into, change them, and save the sound as a
WAV file. This guide is for using the program. How it is built and how it was
checked is in `docs/nvda-and-gui.md` in the repository,
<https://github.com/dengopaiv/stspeech>.

## Starting it

Run `stspeech_gui.exe`. There is nothing to install: it is one file, for
64-bit Windows, and it can be kept anywhere. It writes no settings and no
files except the WAV files you save, so it starts the same way every time.

The file is not code-signed, so Windows may ask whether to run it the first
time. It has been tested on Windows 11 only.

The focus starts in the text box, which holds a sample sentence. Press F5 to
hear it, Escape to stop it.

## The window, in Tab order

| Control | Key | What it does |
|---|---|---|
| Text to speak | Alt+T | What to say. Enter starts a new line; Tab moves on; Ctrl+A selects everything. |
| Phoneme input | Alt+P | Check it when the text box holds phonemes and not English. The box is then called "Text to speak, as phonemes". |
| Read numbers as words | Alt+W | Off, "1986" is "one nine eight six", as in 1986. On, it is "one thousand nine hundred and eighty six". Has no effect on phonemes. |
| Rate (%) | Alt+R | 25 to 400. 200 is twice as fast. |
| Pitch (%) | Alt+I | 50 to 200. 50 is an octave down, 200 an octave up. |
| Inflection (%) | Alt+N | 0 to 200. 0 is a monotone, 200 doubles every rise and fall. |
| Volume (%) | Alt+V | 0 to 100. |
| Speak | Alt+S | Says the text. Pressed while it is speaking, it starts again from the beginning. |
| Stop | Alt+O | Stops the speech. |
| Convert to phonemes | Alt+C | Replaces the text with its phonemes and checks Phoneme input, ready for editing. |
| Save audio as WAV | Alt+A | Asks for a file name and saves what Speak would say: 44100 Hz, 16 bit, mono. |
| Phonemes spoken | Alt+K | Read only: the phonemes of the last thing spoken. It can be read and copied from. |

100% in all four settings is the original voice. In those boxes, Up and Down
change the number by one, or type a number. A number outside the range is put
right when you speak or save, and the status bar says so. An empty box becomes
100.

## Shortcut keys

They work from anywhere in the window, and all but Ctrl+A are in the menus too.

| Key | Action |
|---|---|
| F5 | Speak |
| Escape | Stop. It never closes the window |
| Ctrl+P | Convert the text to phonemes |
| Ctrl+S | Save the audio as a WAV file |
| Ctrl+0 | Put rate, pitch, inflection and volume back to 100 |
| Ctrl+A | Select everything in the box you are in |
| Alt+F, Alt+E, Alt+H | The File, Speech and Help menus |
| Alt+F4 | Exit |

## With a screen reader

Every control is a standard Windows control with a name. What happened is
written to the status bar at the bottom and does not interrupt: in NVDA,
NVDA+End reads it (NVDA+Shift+End in the laptop layout). A message box opens
only when a file could not be saved.

| Status bar | Meaning |
|---|---|
| "Ready. Engine 1.0.0." | Just started |
| "Speaking, 3.4 seconds." | Playing; the time is the length of the audio |
| "Finished speaking." / "Stopped." | It came to the end / you stopped it |
| "Nothing is playing." | Stop was pressed with nothing to stop |
| "There is nothing to speak: the text box is empty." | With a warning sound |
| "Rate was set to 400%." | A number was out of range; this follows another message |
| "Converted. Phoneme input is on." | The text box now holds phonemes, and has the focus |
| "The text box already holds phonemes." | Convert was pressed with Phoneme input checked |
| "The engine could not convert this text." | Nothing in it has a pronunciation |
| "Saved speech.wav (44100 Hz, 16 bit, mono)." | The file is written |
| "Could not play the audio." | Windows would not play it; is there a sound device? |

## How it reads English

By about 500 spelling rules from 1986, with no dictionary, so irregular words
can come out wrong. Spell them the way they sound, or use phonemes.

- `.` and `?` end a sentence, each with its own melody. `!`, `;` and `:` are read
  as a full stop.
- Accented letters lose their accent, curly quotes and long dashes become plain
  ones, and anything else the ST did not have is skipped.
- A new line is a blank, not the end of a sentence.
- The original took one line of up to 255 characters. Longer text is cut into
  such lines at the end of a sentence if possible, otherwise at a comma or
  between words.

## Phonemes

The easiest way in is to type English, press Ctrl+P, change the result and
press F5. "Hello world." becomes `/HEHLOW WERLD.`

Capitals and small letters are the same. Blanks between phonemes are allowed
and not needed. The examples are what the program itself makes of the words.

**Vowels**

| Phoneme | As in | Example |
|---|---|---|
| `IY` | see | `SIY2` |
| `IH` | sit | `SIHT` |
| `EY` | day | `DEY1` |
| `EH` | bed | `BEHD` |
| `AE` | cat | `KAET` |
| `AA` | top | `TAAP` |
| `AR` | are | `ARR` |
| `AO` | law | `LAO1` |
| `OH` | four | `FOH1R` |
| `OW` | go | `GOW` |
| `UH` | cup | `KUHP` |
| `AH` | jump | `JAH1MP` |
| `UX` | book | `BUX1K` |
| `UW` | you | `YUW` |
| `ER` | bird | `BERD` |
| `AY` | my | `MAY` |
| `OY` | boy | `BOY` |
| `AW` | now | `NAW2` |
| `AX` | capable, the second a | `KEY1PAXBUL` |
| `IX` | a short, weak IH | |

**Consonants**

| Phoneme | As in | Example |
|---|---|---|
| `P` `B` `T` `D` `K` `G` | pet, big, tin, dog, keep, get | `PEHT` |
| `F` `V` `S` `Z` | fish, van, sun, zoo | `VAEN` |
| `TH` | thin | `THIHN` |
| `DH` | this | `DHIHS` |
| `SH` | she | `SHIY` |
| `ZH` | vision | `VIHZHUN` |
| `CH` | church | `CHERCH` |
| `J` | jump | `JAH1MP` |
| `/H` | hot | `/HAAT` |
| `M` `N` | man | `MAEN` |
| `NX` | sing | `SIHNX` |
| `L` `R` `W` `Y` | leg, red, way, yes | `YEHS` |

`/H` needs its stroke; a bare `H` is not a phoneme.

**Pairs written as one:** `UL` (bottle, `BAATUL`), `UM`, `UN` (button,
`BAH1TUN`), `IL`, `IM`, `IN`.

**Others:** `Q` is a short catch in the throat. `WX`, `YX`, `LX` and `RX` are
the endings that the program adds by itself after vowels; they can be written,
but there is seldom a reason to.

**Marks:** `.` `,` `?` `-` pause and shape the melody before them.

**After a phoneme**, one of these:

| Mark | Effect | Measured on `AA` |
|---|---|---|
| `1` to `9` | Stress: the stressed length, and a pitch from a little above the resting one (`1`) to much higher (`9`). It holds through that phoneme, and then falls back | 111 Hz without, 117 Hz with `1`, 144 Hz with `5`, 188 Hz with `9` |
| `<` | Longer, about one and a half times | 11 frames to 17: about 99 ms to 153 ms |
| `>` | Shorter, about half | 11 frames to 6: about 99 ms to 54 ms |

Only one mark to a phoneme.

**If you hear nothing:** one character that is not a phoneme silences the whole
line, as it did in 1986. The usual ones are a bare `H`, `0`, two digits in a
row, and `!`, `;`, `:` or brackets. English typed with Phoneme input checked does it too.

## From the command line

This writes a WAV file without opening the window, through the same code as
the buttons. It exists for the tests, but it can be used:

```
start /wait stspeech_gui.exe --selftest OUT.WAV RATE PITCH INFLECTION VOLUME NUMBERS PHONEMES "TEXT"
start /wait stspeech_gui.exe --selftest hello.wav 100 100 100 100 0 0 "Hello world."
```

The four settings are percentages; NUMBERS and PHONEMES are the two check
boxes as 0 or 1. The exit code is 0 if the file was written, 2 for a wrong
number of arguments, 3 if there was no audio and 4 if the file could not be
written. `start /wait` is for a Command Prompt, which otherwise does not wait
for a program with a window.

## What it does not do

It has one voice, English only, and no dictionary. It does not open text files
or keep settings between runs, and it cannot pause: Escape stops for good. Up
to now nobody has reported using it with NVDA; its names, roles, Tab order and
keys are tested by a program.

## Credits and terms

The synthesiser is A.D. Beveridge and M.N. Day's (1986). The C port is
[Ben Baker's](https://github.com/benbaker76/stspeech), from Andy Gaunt's
svnSpeech, Stefan Stenzel's Windows adaption (with Neill Corlett's Starscream)
and Earx's reverse engineering. This program and the library behind it are
dengopaiv's, written with Claude. The code is under the MIT licence, in
`LICENSE`; a copy has to go along when the program is passed on. The 1986
original was never officially released: its rights were sold in 1986, and
nobody has granted permission or refused it. See the README, "Provenance".
