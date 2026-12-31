# Clicks: what this engine does about them, and what TechnoBeach does

Written 2026-12-20 by dengopaiv, with Claude. The question was how Ben Baker's
port deals with clicks, next to the work done on them in the author's own
TechnoBeach engine. It found one real click, the thump at the start of every
line, and **that was fixed the same day at the author's decision** (section
5). The numbers come from `tools/measure_clicks.py`, which builds variants of
a copy of `src/render.c`; run it to get them again. All are 16-bit sample
units, at 44100 Hz.

## 1. In short

- Between frames, this engine is in good shape. A four-sample fade at the end
  of every frame cuts the step into the next one to well under the steps that
  are part of the voice.
- At the end of a line there is no click.
- **At the start of every line there was one, and it was large**: the first
  sample jumped from silence to about -18000 to -21000, more than half of full
  scale, and took about a fifth of a second to die away. It came from the DC
  blocker starting in the wrong state. Only the Atari ST wave table path
  (`ST_SINE_LUT=1`, the default) had it; the `stspeech.exe` path never did.
- Starting the DC blocker at the right level removed it, and changed nothing
  else: section 5.

## 2. Where clicks can come from here

A frame of the speech list is one glottal period. Every frame starts the three
oscillators again from zero, and that restart *is* the buzz of the voice, so
some step at the frame edge belongs there. A click is a step that does not
belong: at the start or end of a line, or at a frame edge and out of
proportion to the voice around it.

## 3. What Ben's renderer does

| Measure | Where in `render.c` | Both oscillators? | Whose |
|---|---|---|---|
| The last 4 samples of each frame are scaled by 0.8, 0.6, 0.4, 0.2 | `kFade`, end of `GenerateFrame` | yes | `stspeech.exe`'s, per the file's header; kept by the port |
| 256 samples of silence after the last frame | `ST_TAIL_SAMPLES` | yes | the same |
| Filter and noise state cleared for each line | `StRenderInit` | yes | the same |
| DC blocker, one pole at 0.9995 (about 3.5 Hz), in place of the ST's AC-coupled output | `ST_DC_POLE`, `dcIn`/`dcOut` | ST path only | Ben's |
| Loud samples stop at full scale instead of wrapping round to the other sign | `ToSampleClamped` | ST path only | Ben's. The `exe` path wraps, as the original does |

There is no low-pass filter, no fade in and no longer fade out.

**The fade works.** "Edge" is the step from one sounding frame into the next,
"inner" the largest step inside a frame, and "edge > inner" counts the frames
whose edge is the sharpest thing in them.

| Line | Oscillator | Fade | Edge, median | Edge, max | Edge > inner |
|---|---|---|---|---|---|
| "Seven ships sailed into the harbour." | exe | on | 458 | 2843 | 45 of 208 |
| | exe | off | 2290 | 14216 | 139 of 208 |
| | ST, blocker settled | on | 1338 | 3620 | 5 of 208 |
| | ST, blocker settled | off | 2879 | 13832 | 41 of 208 |
| "It is a hot pot, but the cat took it to the top." | exe | on | 762 | 2843 | 63 of 188 |
| | exe | off | 3604 | 14216 | 138 of 188 |
| | ST, blocker settled | on | 1655 | 4664 | 17 of 188 |
| | ST, blocker settled | off | 3574 | 12561 | 59 of 188 |

("ST, blocker settled" is the engine as it is now, with the fix of section 5;
before it, the fault of section 4 got into these figures.) The fade brings the worst edge down
to between a fifth and a little over a third of what it was. It helps the `exe` path more,
where the frame's last level is a fifth of itself and the next frame starts at
zero. On the ST path the level at a restart is not exactly zero, so part of
the step stays. On a steady vowel ("AA4") it makes almost no difference there:
1029 with, 921 without.

**One small side effect.** A silent frame in the middle of a line is faded
too. If the DC blocker is still settling after the sound before it, each
silent frame is pulled towards zero and then released again: a faint tick at
the frame rate in the first part of a pause, 56 to 364 in the median where it
is 0 without the fade. (The worst step in a pause, about 3500, is there
without the fade as well.)

## 4. The thump at the start of a line, before the fix

This section describes the engine as it was; `st-zero` in the script.

With no sound playing, the ST's DAC does not rest at zero. The wave table's
zero goes through the volume table to a level of about one unit, which is
-19776 after the gain. The DC blocker's job is to take that off, but
`StRenderInit` cleared `dcIn` and `dcOut`, which says "the level before this
line was 0". So the first sample was taken as a jump from 0 to the resting
level, and the blocker let it through and then removed it at its own slow
speed (2000 samples, 45 ms, to fall to about a third).

| Line | First sample | At 10 ms | At 50 ms |
|---|---|---|---|
| "Hello world." | -18048 | -13054 | -7001 |
| "Seven ships ..." | -21120 | -12874 | -8893 |
| "It is a hot pot, ..." | -19776 | -13312 | -2827 |
| "," on its own, which should be silence | -19776 | -15861 | -6564 |
| any of these, `exe` oscillator | 0 | 0 to 3671 | -315 to 4076 |

The last row is the voice itself, which by then has started.

What followed from it:

- Every line started with a thump, so in the library every queued line did:
  each utterance NVDA sends, each letter when spelling, each piece of a long
  paragraph. **The NVDA add-on and the GUI both had it.**
- A pause was not silent at the start of a line. The comma alone came out as
  a thump, and the fade chopped it at the frame rate, with steps up to 12976.
- It took up headroom. "AA4" peaked at 32466, just short of clipping, where
  the voice alone needs 15157, and the line "a" did clip, for 3 samples.

It was never in `stspeech.exe`, whose sine table starts at 0. Nor is it likely
on a real ST, where the output stage has been at its resting level since long
before the program speaks; that is reasoning, not a measurement of an ST.

## 5. The fix

The blocker now starts as if the DAC had been resting. In `StRenderInit`, on
the ST path only:

```c
r->dcIn = -((double)kAyVolume[kStDacVol[0][0]] +
            kAyVolume[kStDacVol[0][1]] + kAyVolume[kStDacVol[0][2]]);
```

| Line | First sample, before | After | Peak, before | After | Worst edge, before | After |
|---|---|---|---|---|---|---|
| "Hello world." | -18048 | 1727 | 19270 | 14967 | 12054 | 2996 |
| "Seven ships ..." | -21120 | -1344 | 21120 | 17928 | 10561 | 3620 |
| "It is a hot pot, ..." | -19776 | 0 | 29095 | 15523 | 11729 | 4664 |
| "AA4" | -19776 | 0 | 32466 | 15157 | 13823 | 1323 |
| "," | -19776 | 0 | 19776 | 0 (silence) | | |

The two first samples that are not 0 belong to lines that open with a hiss
("Hello", "Seven"), where noise starts at once, as it should.

The voice itself does not change. The blocker is linear, so the two versions
differ by the dying thump and nothing else: on "Hello world." by 6565 at
50 ms, 240 at 200 ms, 27 at 300 ms and 1 at 500 ms.

Checked on the fifteen lines of `tools/test_api.py`, with `stspeech -W` built
before and after the change:

- `ST_SINE_LUT=0`, the `stspeech.exe` path: **15 of 15 files byte-identical.**
- The ST path: every file the same length; every first sample 0, 1727 or
  -1344 where it had been -18048 to -21120; from 200 ms on the two differ by
  at most 241, from 300 ms by at most 27, from 500 ms by at most 1. No line
  clips any more.

So `stspeech -W` with the default oscillator no longer writes the files it
wrote before this. `tools/test_api.py` now fails if the thump comes back: a
comma on its own has to be silence, and no line may start with a jump. The fix
has not been offered to Ben Baker, whose path it is; that is the author's to
decide.

## 6. What TechnoBeach does

TechnoBeach is the author's own engine for the same synthesiser: 22050 Hz, a
logarithmic DAC model, and frames whose length is not tied to the pitch. Its
output never goes negative before correction, so it had the same DC problem
in a worse form, and the work on it went on from February to March 2026:

| Measure | Now | Kind |
|---|---|---|
| Silence of three frames before and after the utterance | kept | gives the fades room |
| DC removed: by a 20 Hz high-pass at first, now by subtracting the utterance's mean | kept | needs the whole utterance at once |
| Fade in over 132 samples (6 ms) | kept | hides the start |
| Smooth fade out over about 2.5 frames, following the rate | kept | hides the end |
| One-pole low-pass, at about 5 kHz at first, 8 kHz now | kept | softens every edge, and the voice with them |
| Silence made to carry no blend from the sound before it | kept | removes the cause of a click after the last sound |
| Blend weights kept in range; a blend that read the wrong neighbour corrected | kept | removes the cause of a click inside words |
| A fade in over whole frames | dropped | it cut into consonants |
| Cutting two frames off the end | dropped | replaced by fixing the silence |

Its own comparison of the engine before and after this work gives the same
picture as sections 4 and 5: the first sample went from -12843 to 0, and the last
from a level of 807 to 0.

## 7. Side by side

| | Ben's port | TechnoBeach |
|---|---|---|
| Start of a line | silent since the fix of section 5; a thump before it (ST path) | silent: pad and fade in |
| End of a line | silent: faded last frame, then 256 zeros | silent: pad and fade out |
| Between frames | 4-sample fade | low-pass over everything |
| DC | running high-pass | mean of the utterance |
| Cost to the voice | none measured | some high frequencies, from the low-pass |

Should any of TechnoBeach's work be brought over? On these numbers, no:

- A **fade in** would have hidden the first step but not the thump, which
  lasted about 200 ms against the fade's 6. Section 5 removes the cause.
- A **fade out** has nothing to do; the lines already end at 0.
- A **low-pass** would dull the voice, and this port is wanted for how close
  it sounds. The edges it would soften are already below the steps of the
  voice.
- **Subtracting the mean** needs the whole utterance before the first sample,
  and the add-on plays while it renders.
- The **blend fixes** were for faults in TechnoBeach's own blending, which
  this port does not share: it transcribes the original's.

Listening: the author installed add-on 0.1.1, which has the fix, in NVDA on
2026-12-20 and reported that it works. No closer listening, and no comparison by
ear of before and after, is recorded.
