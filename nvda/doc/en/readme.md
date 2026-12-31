# STSPEECH Atari ST (Ben Baker's port)

A speech synthesizer for NVDA: the 1986 Atari ST text-to-speech program
**STSPEECH V2.0** by A.D. Beveridge and M.N. Day, in Ben Baker's portable C
port. The pronunciation rules, the phonemes and the wave table are the Atari
ST program's own, and the hiss is modelled on its sound chip.

## Installing and choosing it

It needs 64-bit NVDA 2026.1 or later.

1. Open the `.nvda-addon` file, agree to install it, and let NVDA restart.
   Installing a newer version over an older one keeps your settings.
2. Press NVDA+Control+S and choose "STSPEECH Atari ST (Ben Baker's port)".

The settings below are in NVDA's Speech settings (NVDA+Control+V) and in the
synth settings ring. It can be installed beside the TechnoBeach `stspeech`
add-on; they are separate synthesizers.

## What you hear

At NVDA's default rate, pitch and inflection (50) and volume 100, every line
is what the port's own command line program produces, sample for sample
(numbers apart: see below): the 1986 pronunciation rules, and the 1986 melody
into a full stop or question mark. The sound has not been compared with a
recording of a real Atari ST. The settings move away from that:

| Setting | 0 | 50 | 100 |
|---|---|---|---|
| Rate | half speed | the original | three times as fast |
| Pitch | an octave down | the original | an octave up |
| Inflection | a monotone | the original melody | twice as wide |
| Volume | silent | half | the original level |

Rate does not change the pitch, and pitch does not change the rate.

**Read numbers as words** (on by default) says "1986" as "one thousand nine
hundred and eighty six". Turn it off to hear numbers read one digit at a time,
as the original program reads them. It changes the words, not the voice.

Capital letters are announced with a higher pitch, as NVDA asks, and spelled
letters use the original program's own letter names.

## What it does not do

- English only, by the original's 1986 rules. There is no dictionary, so
  irregular words come out the way the rules say them.
- One voice.
- The original reads one line of up to 255 characters at a time. Longer text
  is cut into such lines at the end of a sentence, or at a comma, or between
  words, and each is spoken as the original would speak it alone.

- Accented letters are read without their accent, and characters the Atari ST
  did not have, such as emoji, are skipped.

## Changes

- **0.1.1** (2026-12-20): every line, and every letter when spelling, used to
  begin with a thump. Fixed; the voice itself is the same.
- **0.1.0** (2026-12-18): the first version.

## Credits

- **A.D. Beveridge and M.N. Day**: the synthesiser, 1986.
- **Earx**: reverse engineering of the ST binary, 2006.
- **Neill Corlett**: the Starscream 68000 emulator in Stefan Stenzel's
  Windows version.
- **Stefan Stenzel**: the Windows adaption, and sharing what source he had.
- **Andy Gaunt**: svnSpeech, the C port this grew from.
- **Ben Baker**: tracking the source down, and the restoration this add-on
  speaks with (MIT licence, included as LICENSE.txt).
- **dengopaiv**: the library interface, this add-on and its GUI.

The original program was never officially released, and its rights were sold
in 1986. A.D. Beveridge has said he does not object to work derived from it;
nobody has granted permission and nobody has refused it. See the README of
<https://github.com/benbaker76/stspeech> for the full account. The source of
this add-on is at <https://github.com/dengopaiv/stspeech>.
