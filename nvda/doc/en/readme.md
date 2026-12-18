# STSPEECH Atari ST (Ben Baker's port)

A speech synthesizer for NVDA: the 1986 Atari ST text-to-speech program
**STSPEECH V2.0** by A.D. Beveridge and M.N. Day, as Ben Baker's portable C
port reproduces it, sample for sample, with the Atari ST's own wave table and
the sound chip's own hiss.

## What you hear

At NVDA's default rate, pitch and inflection (50) and volume 100, every line
is spoken exactly as the original program speaks it (numbers apart: see below): the same pronunciation
rules, the same melody into a full stop or question mark, the same samples.
The settings move away from that:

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
<https://github.com/benbaker76/stspeech> for the full account.
