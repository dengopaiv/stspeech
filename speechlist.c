/*
 * speechlist.c - phoneme list -> speech list.
 *
 * A transcription of the buildlist routines of the original Atari ST
 * program.  The 68000 is in original/: STSPEECH.s is a Ghidra listing of the
 * binary carrying the author's own symbol names, and STSPEECH_earx.s is the
 * older hand-annotated disassembly the L00xx labels below come from.  Each
 * function names its label so the two can be read side by side.
 *
 *   BuildFrames          L007D   walk the phoneme list, emit frames
 *   WriteTransition      L00A1   ramp all six parameters over a boundary
 *   RampFrequency        L00A2   interpolate one formant frequency
 *   RampAmplitude        L00A9   interpolate one amplitude
 *   ScaleByProportion    L00B0   none / half / whole of a steady state value
 *   FreqToStep           L00B3   frequency  -> oscillator step
 *   AmpToWaveIndex       L00B4   amplitude  -> wave bank index
 *   ApplyHissAndPitch    L008C   fill in hiss period, then the pitch contour
 *   WriteFixedPitch      L0096   a stressed phoneme holds one pitch
 *   ShapePitchBeforeMark L0098   rise into "." , fall into "?"
 *
 * Several of the routines depend on 68000 details that are easy to lose in
 * translation - byte-wide arithmetic that wraps, DIVS leaving the remainder
 * in the high word of the destination, and signed byte comparisons.  Those
 * spots are commented individually; changing them changes the audio.
 */

#include "speechlist.h"

#include "render.h"
#include "sttypes.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Phoneme offsets the builder special cases                           */
/* ------------------------------------------------------------------ */

/* .ph holds a byte offset into Phoneme[], not an index. */
#define PH_OFF(index) ((short)((index) * (int)sizeof(PHONEME)))

static const short kPhR = PH_OFF(37);      /* "R "; skips the f1 blend  */
static const short kPhMaxCon = PH_OFF(62); /* "S "; last consonant     */
static const short kPhDot = PH_OFF(64);    /* ". "; pitch rises into it */
static const short kPhQuery = PH_OFF(66);  /* "? "; pitch falls into it */
static const short kPhSpace = PH_OFF(67);  /* "  "                      */

/* Resting pitch period.  The contour always drifts back towards this. */
#define ST_BASE_PITCH 0x42

/* Frames in the ST's SPCHBUFF. */
#define ST_SPEECH_FRAMES 1024

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static PHONEME *GetPh(PHONEME baseArray[], short byteOffset)
{
	return &baseArray[byteOffset / (int)sizeof(PHONEME)];
}

/* SWAP Dn - exchanges the two halves of a 32 bit register. */
static UINT32 SwapWords(UINT32 source)
{
	return (source << 16) | (source >> 16);
}

/* L00B0: 0 gives nothing, 1 gives half, anything else the whole value. */
static __int16 ScaleByProportion(__int16 value, __int8 proportion)
{
	if (proportion == 0)
		return 0;

	if (proportion != 1)
		return value;

	return value >> 1;
}

/* L00B3: formant frequency -> oscillator step, rounded. */
static UINT16 FreqToStep(UINT16 freq)
{
	return (UINT16)((freq + 0x10) >> 5);
}

/* L00B4: amplitude -> wave bank index.  Everything below the threshold
 * collapses to silence, which is what makes quiet frames drop out. */
static UINT8 AmpToWaveIndex(__int8 amp)
{
	amp = (__int8)((amp * 3) - 0x59);

	if (amp < 0)
		amp = 0;

	return (UINT8)(amp >> 2);
}

/* ------------------------------------------------------------------ */
/* Parameter ramps                                                     */
/* ------------------------------------------------------------------ */

/*
 * L00A2: writes `frames` oscillator steps interpolating from `from` to `to`,
 * starting half a step in.
 *
 * Where a frame already holds a value - the ramps either side of a boundary
 * overlap - the more extreme of the two wins, so a falling ramp keeps the
 * lower value and a rising ramp the higher.
 */
static void RampFrequency(short from, short to, __int8 frames,
                          unsigned __int8 *dest)
{
	INT16 diff;
	INT32 stepPerFrame;
	int descending;
	short i;

	if (frames == 0)
		return;

	/*
	 * SUB.W / EXT.L / DIVS.  DIVS leaves (remainder << 16) | quotient in the
	 * register, so the TST.L that picks the comparison below is really
	 * testing the sign of the remainder - which is only negative when the
	 * division was inexact *and* the difference was negative.
	 */
	diff = (INT16)(to - from);
	stepPerFrame = diff / frames;
	descending = ((diff % frames) < 0);

	from = (short)(from + (short)((INT16)stepPerFrame >> 1));

	for (i = 0; i < frames; i++)
	{
		/* CMP.B / BGT / BGE are signed byte comparisons. */
		INT8 step = (INT8)FreqToStep((UINT16)from);

		if (*dest == 0)
			*dest = (unsigned __int8)step;
		else if (descending)
		{
			if (step < (INT8)*dest)
				*dest = (unsigned __int8)step;
		}
		else
		{
			if (step > (INT8)*dest)
				*dest = (unsigned __int8)step;
		}

		from = (short)(from + (short)stepPerFrame);
		dest += sizeof(SpeakBuff);
	}
}

/*
 * L00A9: the same idea for an amplitude, but the accumulator keeps 16 bits
 * of fraction in the low half of a 32 bit register, hence the SWAPs.
 */
static void RampAmplitude(short from, short to, char frames,
                          unsigned __int8 *dest)
{
	UINT32 accum;
	INT32 stepPerFrame;
	short i;

	if (frames == 0)
		return;

	accum = (UINT32)(from & 0xFF);

	/* Byte subtract, scaled up to a 16 bit fraction before dividing. */
	stepPerFrame = (unsigned char)to - (unsigned char)from;
	stepPerFrame = stepPerFrame << 8;
	stepPerFrame = (signed __int16)stepPerFrame / frames;
	stepPerFrame = stepPerFrame << 8;

	/* Start half a step in, as above. */
	accum = SwapWords(accum);
	accum += (UINT32)(stepPerFrame >> 1);
	accum = SwapWords(accum);

	for (i = 0; i < frames; i++)
	{
		UINT8 index = AmpToWaveIndex((__int8)accum);

		if (*dest == 0)
			*dest = index;
		else if (stepPerFrame < 0)
		{
			if (index < *dest)
				*dest = index;
		}
		else
		{
			if (index > *dest)
				*dest = index;
		}

		accum = SwapWords(accum);
		accum += (UINT32)stepPerFrame;
		accum = SwapWords(accum);

		dest += sizeof(SpeakBuff);
	}
}

/*
 * L00A1: ramp all three formants and all four amplitudes at once.
 *
 * The amplitude arguments look odd because the assembler leaves the high
 * byte of the register holding leftovers from an earlier calculation; only
 * the low byte is ever used, so the high bits are irrelevant.
 */
static void WriteTransition(SpeakBuff *frames, GLOBALSVARS *vars)
{
	RampFrequency(vars->copyf1, vars->f1, vars->lengtha,
	              &frames[vars->copylength].AStep);
	RampFrequency(vars->copyf2, vars->f2, vars->lengtha,
	              &frames[vars->copylength].BStep);
	RampFrequency(vars->copyf3, vars->f3, vars->lengtha,
	              &frames[vars->copylength].CStep);

	RampAmplitude((vars->copyf3 & 0xff00) + vars->copyamp1,
	              (vars->f3 & 0xff00) + vars->amp1, vars->lengthb,
	              &frames[vars->copylengthb].AWaveIdx);

	RampAmplitude((vars->copyf3 & 0xff00) + vars->copyamp2,
	              (vars->f3 & 0xff00) + vars->amp2, vars->lengthb,
	              &frames[vars->copylengthb].BWaveIdx);

	RampAmplitude((vars->copyf3 & 0xff00) + vars->copyamp3,
	              (vars->f3 & 0xff00) + vars->amp3, vars->lengthb,
	              &frames[vars->copylengthb].CWaveIdx);

	RampAmplitude((vars->copyf3 & 0xff00) + vars->copyamphiss,
	              (vars->f3 & 0xff00) + vars->amphiss, vars->lengthb,
	              &frames[vars->copylengthb].HissLevel);
}

/* ------------------------------------------------------------------ */
/* Pitch contour                                                       */
/* ------------------------------------------------------------------ */

/*
 * L0096: a phoneme carrying a stress marker holds one pitch for its whole
 * length.  The value stays put afterwards - the caller's contour picks up
 * from there rather than jumping back to the resting pitch.
 */
static void WriteFixedPitch(INT8 rate, SpeakBuff **frames, INT8 lastFrame,
                            INT8 *pitch)
{
	/* The rate is read as an unsigned byte; the rest is byte arithmetic. */
	INT8 value = (INT8)(ST_BASE_PITCH - (INT8)(3 * (unsigned char)rate));

	do
	{
		(*frames)->PitchPeriod = value;
		(*frames) += 1;
	} while (--lastFrame != -1);

	*pitch = value;
}

/*
 * L0098: shape the pitch running into a punctuation mark - rising for a full
 * stop, falling for a question mark, and a shorter rise for anything else.
 */
static void ShapePitchBeforeMark(PPL *base, PPL *ppl, SpeakBuff *frames)
{
	INT8 span = -20;
	INT32 back = 0;
	INT8 direction;
	INT32 offset;
	INT8 delta;

	/*
	 * L0099: walk back over the phonemes in front of the mark, adding up
	 * their lengths, until the running byte total stops being negative.
	 *
	 * A mark near the start of the line sends this walk off the front of the
	 * buffer.  On the ST it lands on the $FFFFFFFF that sits in front of
	 * BUFFER and stops; here the start of the list has to be checked for.
	 */
	for (;;)
	{
		PPL *prev;

		back -= 4;
		prev = (PPL *)((char *)ppl + back);

		if (prev < base)
			break;
		if (prev->ph < 0)
			break;
		if (prev->ph > kPhMaxCon)
			break;

		span = (INT8)(span + prev->length);
		if (span >= 0)
		{
			span = 0;
			break;
		}
	}

	span = (INT8)(span + 0x14);

	if (span == 0)
		return;

	if (ppl->ph == kPhDot)
	{
		direction = 1;
	}
	else if (ppl->ph == kPhQuery)
	{
		direction = -1;
	}
	else
	{
		direction = 1;
		span = (INT8)(((unsigned char)span >> 1) + 1);
	}

	/* MULS #$FFF7 - the offset is in bytes, nine per frame. */
	offset = (INT32)span * -9;
	delta = 0;

	/* Runs up to and including the current frame (BLE, not BLT). */
	do
	{
		delta = (INT8)(delta + direction);
		*((unsigned char *)frames + offset) += (unsigned char)delta;
		offset += 9;
	} while (offset <= 0);
}

/*
 * L008C: two passes over the finished list - one to stamp in each phoneme's
 * hiss period, one to lay down the pitch contour.
 */
static void ApplyHissAndPitch(PPL pplBuffer[], PHONEME PhonemeArray[],
                              SpeakBuff frameBuffer[])
{
	PPL *ppl = pplBuffer;
	SpeakBuff *frames = frameBuffer;
	INT8 pitch;

	/* L008D: hiss period, straight from the phoneme definition. */
	while (ppl->ph >= 0)
	{
		short i;

		for (i = 0; i < ppl->length; i++)
		{
			frames->HissFreq = GetPh(PhonemeArray, ppl->ph)->hf_pitch;
			frames++;
		}

		ppl++;
	}

	/* L0090: pitch.  The running value survives across phonemes. */
	ppl = pplBuffer;
	frames = frameBuffer;
	pitch = ST_BASE_PITCH;

	while (ppl->ph >= 0)
	{
		INT8 lastFrame = ppl->length - 1;

		if (lastFrame >= 0)
		{
			if (ppl->ph != kPhSpace)
			{
				if (ppl->ph > kPhMaxCon)
				{
					ShapePitchBeforeMark(pplBuffer, ppl, frames);
					pitch = ST_BASE_PITCH;
				}
				else if (ppl->rate != 0)
				{
					WriteFixedPitch(ppl->rate, &frames, lastFrame, &pitch);
					ppl++;
					continue;
				}
			}

			/* L0092: drift one step back towards the resting pitch per
			 * frame until it gets there. */
			do
			{
				frames->PitchPeriod = pitch;

				if (pitch != ST_BASE_PITCH)
				{
					if (pitch < ST_BASE_PITCH)
						pitch++;
					else
						pitch--;
				}

				frames++;
			} while (--lastFrame != -1);
		}

		ppl++;
	}
}

/* ------------------------------------------------------------------ */
/* The main pass                                                       */
/* ------------------------------------------------------------------ */

/*
 * L007D: for each phoneme, ramp in from the previous one, hold the steady
 * state, then compute the boundary values for the next.
 *
 * lengtha / lengthb are how many frames the incoming frequency and amplitude
 * transitions occupy; copylength / copylengthb track how much of the current
 * phoneme has been written.
 */
static void BuildFrames(PPL pplBuffer[], PHONEME PhonemeArray[],
                        SpeakBuff frameBuffer[], GLOBALSVARS *vars)
{
	PPL *ppl = &pplBuffer[0];
	SpeakBuff *frames = &frameBuffer[0];

	for (;;)
	{
		short current, next;
		short value;
		short steadyFrames;
		short i;

		current = ppl->ph;

		if (current < 0)
			break;

		/* Steady state of the phoneme we are starting. */
		vars->f1 = GetPh(PhonemeArray, current)->f1;
		vars->f2 = GetPh(PhonemeArray, current)->f2;
		vars->f3 = GetPh(PhonemeArray, current)->f3;
		vars->amp1 = GetPh(PhonemeArray, current)->amp1;
		vars->amp2 = GetPh(PhonemeArray, current)->amp2;
		vars->amp3 = GetPh(PhonemeArray, current)->amp3;
		vars->amphiss = GetPh(PhonemeArray, current)->amph;

		vars->copylength = 0;
		vars->copylengthb = 0;

		/* A short phoneme cannot hold a longer transition than it has. */
		if (vars->lengtha > ppl->length)
			vars->lengtha = ppl->length;
		if (vars->lengthb > ppl->length)
			vars->lengthb = ppl->length;

		/* Ramp in from wherever the previous phoneme left off. */
		WriteTransition(frames, vars);

		vars->copylength = vars->lengtha;
		vars->copylengthb = vars->lengthb;
		vars->copyf1 = vars->f1;
		vars->copyf2 = vars->f2;
		vars->copyf3 = vars->f3;
		vars->copyamp1 = vars->amp1;
		vars->copyamp2 = vars->amp2;
		vars->copyamp3 = vars->amp3;
		vars->copyamphiss = vars->amphiss;

		next = ppl[1].ph;

		if (next < 0)
			break;

		/*
		 * The higher ranked of the two phonemes dictates the shape of the
		 * boundary; if that is the next one, swap them so the code below
		 * always reads the parameters off `current`.
		 */
		if (GetPh(PhonemeArray, current)->rank <
		    GetPh(PhonemeArray, next)->rank)
		{
			short swap;

			vars->f_int_trans = GetPh(PhonemeArray, next)->f_int_trans;
			vars->lengtha = GetPh(PhonemeArray, next)->f_ext_trans;
			vars->a_int_trans = GetPh(PhonemeArray, next)->a_int_trans;
			vars->lengthb = GetPh(PhonemeArray, next)->a_ext_trans;

			swap = current;
			current = next;
			next = swap;
		}
		else
		{
			/* L0080 */
			vars->lengtha = GetPh(PhonemeArray, current)->f_int_trans;
			vars->f_int_trans = GetPh(PhonemeArray, current)->f_ext_trans;
			vars->lengthb = GetPh(PhonemeArray, current)->a_int_trans;
			vars->a_int_trans = GetPh(PhonemeArray, current)->a_ext_trans;
		}

		/* L0081 / L0082 */
		if (ppl->length < vars->lengtha)
			vars->lengtha = ppl->length;
		if (ppl->length < vars->lengthb)
			vars->lengthb = ppl->length;

		/*
		 * L0083: the boundary value is a proportion of the neighbour's
		 * steady state plus this phoneme's own fixed contribution.  "R " is
		 * excluded from the f1 blend.
		 */
		value = 0;
		if (next != kPhR)
			value = ScaleByProportion(GetPh(PhonemeArray, next)->f1,
			                          GetPh(PhonemeArray, current)->propf1f2);
		value += GetPh(PhonemeArray, current)->f1cont;
		vars->f1 = value;

		value = ScaleByProportion(GetPh(PhonemeArray, next)->f2,
		                          GetPh(PhonemeArray, current)->propf1f2);
		value += GetPh(PhonemeArray, current)->f2cont;
		vars->f2 = value;

		value = ScaleByProportion(GetPh(PhonemeArray, next)->f3,
		                          GetPh(PhonemeArray, current)->propf3);
		value += GetPh(PhonemeArray, current)->f3cont;
		vars->f3 = value;

		value = ScaleByProportion(GetPh(PhonemeArray, next)->amp1,
		                          GetPh(PhonemeArray, current)->propa);
		value += GetPh(PhonemeArray, current)->a1cont;
		vars->amp1 = (__int8)value;

		value = ScaleByProportion(GetPh(PhonemeArray, next)->amp2,
		                          GetPh(PhonemeArray, current)->propa);
		value += GetPh(PhonemeArray, current)->a2cont;
		vars->amp2 = (__int8)value;

		value = ScaleByProportion(GetPh(PhonemeArray, next)->amp3,
		                          GetPh(PhonemeArray, current)->propa);
		value += GetPh(PhonemeArray, current)->a3cont;
		vars->amp3 = (__int8)value;

		value = ScaleByProportion(GetPh(PhonemeArray, next)->amph,
		                          GetPh(PhonemeArray, current)->propa);
		value += GetPh(PhonemeArray, current)->ahcont;
		vars->amphiss = (__int8)value;

		/* L0086: hold the steady state across whatever is left between the
		 * two transitions. */
		steadyFrames = ppl->length - (__int8)vars->copylength - vars->lengtha;

		for (i = 0; i < steadyFrames; i++)
		{
			frames[vars->copylength].AStep =
			    (unsigned char)FreqToStep(vars->copyf1);
			frames[vars->copylength].BStep =
			    (unsigned char)FreqToStep(vars->copyf2);
			frames[vars->copylength].CStep =
			    (unsigned char)FreqToStep(vars->copyf3);
			vars->copylength += 1;
		}

		/* L0089: the same for the amplitudes, which have their own timing. */
		steadyFrames = ppl->length - vars->copylengthb - vars->lengthb;

		for (i = 0; i < steadyFrames; i++)
		{
			frames[vars->copylengthb].AWaveIdx = AmpToWaveIndex(vars->copyamp1);
			frames[vars->copylengthb].BWaveIdx = AmpToWaveIndex(vars->copyamp2);
			frames[vars->copylengthb].CWaveIdx = AmpToWaveIndex(vars->copyamp3);
			frames[vars->copylengthb].HissLevel =
			    AmpToWaveIndex(vars->copyamphiss);
			vars->copylengthb++;
		}

		/* L008B: ramp out towards the boundary values. */
		WriteTransition(frames, vars);

		vars->copyf1 = vars->f1;
		vars->copyf2 = vars->f2;
		vars->copyf3 = vars->f3;
		vars->copyamp1 = vars->amp1;
		vars->copyamp2 = vars->amp2;
		vars->copyamp3 = vars->amp3;
		vars->copyamphiss = vars->amphiss;
		vars->lengtha = vars->f_int_trans;
		vars->lengthb = vars->a_int_trans;

		frames += ppl->length;
		ppl++;
	}

	frames->PitchPeriod = 0;

	ApplyHissAndPitch(pplBuffer, PhonemeArray, frameBuffer);
}

/* ------------------------------------------------------------------ */

void BuildListSt(PPL pplBuffer[], PHONEME Phoneme[])
{
	GLOBALSVARS vars;
	SpeakBuff *frames;
	int idx = 0;
	int needed = 0;

	memset(&vars, 0, sizeof(vars));

	/* Rewrite the phoneme indices as byte offsets and total up the frames. */
	while (pplBuffer[idx].ph != -1)
	{
		pplBuffer[idx].ph =
		    (short)((size_t)&Phoneme[pplBuffer[idx].ph] - (size_t)&Phoneme[0]);
		needed += pplBuffer[idx].length;
		idx++;
	}

	/*
	 * The ST's SPCHBUFF is a fixed 1024 frames; keep that as the minimum so
	 * binary diffs against captures from the real machine line up.
	 *
	 * ApplyHissAndPitch rewrites the pitch of every frame including the last,
	 * which wipes out the terminator BuildFrames wrote, so one spare zeroed
	 * frame is always kept on the end for the renderer to stop on.
	 */
	if (needed < ST_SPEECH_FRAMES)
		needed = ST_SPEECH_FRAMES;

	frames = (SpeakBuff *)calloc(sizeof(SpeakBuff), needed + 1);
	if (!frames)
		return;

	BuildFrames(pplBuffer, Phoneme, frames, &vars);

	StRenderList(frames, 1);

	free(frames);
}
