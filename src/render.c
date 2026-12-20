/*
 * render.c - turns a speech list into audio, the way STSPEECH.EXE does.
 *
 * STSPEECH.EXE (the Windows adaption by Stefan Stenzel) does NOT emulate the
 * Atari's AY-3-8910.  It runs the original 68000 code to get the SpeakBuff
 * list and then renders that list directly with a small software formant
 * synthesiser: three sine oscillators for the formants plus a filtered noise
 * source for the hiss, at 44100Hz.  This file is a port of that renderer
 * (sub_4556A0 in the binary) and is sample exact against it.
 *
 * The original renders the whole utterance into one 860KB buffer and then
 * hands that to PlaySound.  This port generates the same samples one frame at
 * a time instead, so the caller can stream them to the sound card or to disk
 * without ever holding the utterance in memory.  A frame is still generated in
 * one piece because of the fade below, but a frame is at most 1530 samples.
 *
 * The quirks below are all deliberate - they are what the original does, and
 * dropping any of them changes the sound:
 *
 *   - every frame restarts the three oscillator phases at zero, which is
 *     what produces the glottal pulse;
 *   - the last four samples of every frame are scaled by 0.8/0.6/0.4/0.2 to
 *     take the edge off the click that restart would otherwise make;
 *   - float to int conversion truncates towards zero and keeps the low 16
 *     bits, so loud frames wrap rather than clip;
 *   - the noise source is a plain x *= 3 sequence, not the PSG's LFSR;
 *   - 256 samples of silence are appended after the last frame;
 *   - the utterance stops at ST_MAX_SAMPLES, the size of the original's
 *     fixed PCM area.
 *
 * The cycle accurate PSG emulation lives in 68k/stpsgreplay.cpp and is a
 * better model of real hardware, but it does not sound like STSPEECH.EXE.
 */

#include "render.h"

#include "stwave.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Constants, all lifted from the binary                              */
/* ------------------------------------------------------------------ */

/*
 * ST_SINE_LUT picks which oscillator the renderer runs.
 *
 *   1 (default)  the Atari ST's own wave table, lifted out of STSPEECH.TOS
 *                by tools/extract_st_tables.py.  Three banked 256 entry
 *                waves summed as bytes and played through the PSG volume
 *                DAC, which is what the hardware actually does.
 *
 *   0            stspeech.exe's: a 2048 entry sin() table scaled by 500 and
 *                multiplied by the amplitude, in double precision.  Sample
 *                exact against STSPEECH.EXE.
 *
 * The two do not sound the same, and they are not meant to.  See "Two
 * oscillators" in the README.
 */
#ifndef ST_SINE_LUT
#define ST_SINE_LUT 1
#endif

#define ST_SINE_SIZE    2048 /* entries in the oscillator table       */
#define ST_TAIL_SAMPLES 256  /* silence appended after the last frame */

/* Size of the original's PCM area, 0x5A3EFC - 0x4CC9AC bytes. */
#define ST_MAX_SAMPLES 440744

/* AY-3-8910 logarithmic volume table, 3dB per step (flt_466060). */
static const float kAyVolume[16] = {
    0.0f,   0.01125f, 0.016f, 0.0225f, 0.032f, 0.045f, 0.0625f, 0.09f,
    0.125f, 0.18f,    0.25f,  0.35f,   0.5f,   0.7f,   1.0f,    1.0f};

#if !ST_SINE_LUT
/* pi/1024, one step of a 2048 entry sine table (flt_5A8018). */
static const float kPhaseStep = 3.14159274101257324f / 1024.0f;

static const double kSinePeak = 500.0; /* dbl_5A8010 */
#endif

static const double kHissScale = 8.0e-7; /* dbl_5A8030 */

/* Fade applied to the last four samples of every frame. */
static const double kFade[4] = {0.8, 0.6, 0.4, 0.2};

/*
 * Scales the ST's DAC level, which spans about 2.2 units, into the 16 bit
 * sample the rest of this file deals in.  Chosen so the LUT oscillator comes
 * out at roughly the same loudness as the sin() one, so that flipping
 * ST_SINE_LUT does not change the volume as well as the character.
 */
#define ST_LUT_GAIN 19200.0

/*
 * The ST's YM2149 is clocked at 2MHz.  Its noise generator is a 17 bit LFSR
 * clocked at clock/16/period, so the periods the speech list uses (7..26)
 * put the hiss between about 4.8kHz and 17.9kHz - all of it under Nyquist at
 * 44100, which is why the noise can simply be run at its real rate.
 */
#define ST_PSG_CLOCK 2000000.0

/*
 * The PSG's three channel outputs are summed into one pin and the ST's audio
 * stage is AC coupled, so the DC has to come off somewhere.  A one pole high
 * pass at about 3.5Hz does it without touching anything audible, and unlike
 * subtracting a fixed mid point it copes with the hiss path, where channel C
 * contributes a noise floor with a mean of its own.
 */
#define ST_DC_POLE 0.9995

/* Above this hiss frequency the noise gets a one pole low pass. */
static const double kHissSplit = 8.0;

/* What StRender.state is doing. */
enum
{
	ST_STATE_FRAMES = 0, /* walking the speech list   */
	ST_STATE_TAIL,       /* emitting trailing silence */
	ST_STATE_END
};

/* ------------------------------------------------------------------ */
/* Oscillator table                                                    */
/* ------------------------------------------------------------------ */

#if !ST_SINE_LUT

static int g_tablesBuilt;
static float g_sine[ST_SINE_SIZE];

#else

/*
 * One clock of the PSG's noise generator.  17 bit LFSR, taps at bits 0 and 3;
 * the output is the bit that falls off the bottom.
 */
static void StepNoise(StRender *r)
{
	unsigned int bit = (r->lfsr ^ (r->lfsr >> 3)) & 1u;

	r->lfsr = (r->lfsr >> 1) | (bit << 16);
}

#endif /* ST_SINE_LUT */

#if !ST_SINE_LUT

/*
 * Fills the oscillator table with 500 * sin().  The original walks it two
 * entries at a time, accumulating the phase by adding the float step twice
 * per iteration; that is kept so the rounding matches.
 */
static void BuildSineTable(void)
{
	double phase = 0.0;
	int i;

	for (i = 0; i < ST_SINE_SIZE; i += 2)
	{
		double first = sin(phase);
		double second = kPhaseStep + phase;

		phase = kPhaseStep + second;

		g_sine[i] = (float)(first * kSinePeak);
		g_sine[i + 1] = (float)(sin(second) * kSinePeak);
	}
}

#endif /* !ST_SINE_LUT */

/* Truncates towards zero and keeps the low 16 bits, as the original does. */
static short ToSample(double v)
{
	return (short)(int)v;
}

#if ST_SINE_LUT
/*
 * The ST path saturates instead.  Wrapping is a property of stspeech.exe's
 * float to int conversion, not of the ST: the PSG drives an analogue mixer
 * whose output is bounded by construction, so on real hardware a loud frame
 * runs out of headroom rather than flipping sign.
 */
static short ToSampleClamped(double v)
{
	if (v >= 32767.0)
		return 32767;
	if (v <= -32768.0)
		return -32768;

	return (short)(int)v;
}
#endif

/* ------------------------------------------------------------------ */
/* Generating                                                          */
/* ------------------------------------------------------------------ */

/*
 * Reads the record at r->rec and works out the oscillator steps, amplitudes
 * and hiss colouring for it.  Returns 0 if the utterance ends here, either
 * because the list is done or because the frame would not fit in the
 * original's PCM area - both of which drop out of the frame loop.
 */
static int LoadFrame(StRender *r)
{
	const unsigned char *rec = r->rec;
	double hissLevel, hissFreq;
	double feedback, gain, tapCur, tapPrev;
	int samples;

	if (!rec[0])
		return 0;

	samples = ST_SAMPLES_PER_UNIT * rec[0];

	/* Stop before running past the end of the original's PCM area. */
	if (r->emitted + (unsigned long)samples * (unsigned long)r->repeat >=
	    r->maxSamples)
		return 0;

	hissLevel = kAyVolume[rec[1] & 0x0F];
	hissFreq = (double)rec[2];

#if ST_SINE_LUT
	{
		/* The replay picks its routine on the hiss level: with none it runs
		 * opwaves, where all three channels are DAC steps, and otherwise
		 * ophiss, which hands channel C to the noise generator and leaves
		 * the DAC with two.  Register 10 keeps this level for the frame. */
		int period = rec[2] & 0x1F;

		if (!period)
			period = 1; /* the PSG reads 0 as 1 */

		r->hissAmp = hissLevel;
		r->useHiss = (rec[1] & 0x0F) != 0;
		r->noiseStep =
		    ST_PSG_CLOCK / 16.0 / (double)period / (double)ST_SAMPLE_RATE;
	}
#endif

	r->stepA = (rec[3] >> 1) + rec[3];
	r->ampA = (double)rec[4];
	r->stepB = (rec[5] >> 1) + rec[5];
	r->ampB = (double)rec[6];
	r->stepC = (rec[7] >> 1) + rec[7];
	r->ampC = (double)rec[8];

	/* On the ST the same byte selects the wave bank rather than scaling the
	 * sample.  The list builder only ever produces 0..15, which is exactly
	 * the number of banks in the table. */
	r->bankA = rec[4] & (ST_WAVE_BANKS - 1);
	r->bankB = rec[6] & (ST_WAVE_BANKS - 1);
	r->bankC = rec[8] & (ST_WAVE_BANKS - 1);

	/*
	 * Hiss colouring.  Low frequencies give a two tap FIR that sweeps from
	 * high pass to flat; high ones give a one pole low pass whose feedback
	 * rises with the frequency.
	 */
	if (hissFreq <= kHissSplit)
	{
		tapPrev = hissFreq * 0.0625 + 0.5;
		tapCur = -1.0 + tapPrev;
		feedback = 0.0;
	}
	else
	{
		tapCur = 0.5;
		tapPrev = 0.5;
		feedback = -1.0 / (hissFreq - kHissSplit) + 1.0;
	}

	/* Compensate the gain for whatever the feedback adds back. */
	gain = hissLevel * kHissScale * (1.0 - feedback);

	r->feedback = feedback;
	r->gainCur = tapCur * gain;
	r->gainPrev = gain * tapPrev;
	r->frameSamples = samples;
	r->repeatLeft = r->repeat;

	return 1;
}

/*
 * Generates one repeat of the current frame into r->buf.  A whole frame at a
 * time because the fade at the end reaches back over samples that have
 * already been written.
 */
static void GenerateFrame(StRender *r)
{
	/* Phases restart every frame - this is the glottal pulse, one frame
	 * being one pitch period. */
	int phaseA = 0, phaseB = 0, phaseC = 0;
	int samples = r->frameSamples;
	short *out = r->buf;
	int n;

	for (n = 0; n < samples; n++)
	{
#if ST_SINE_LUT
		/*
		 * The ST's oscillator.  Its phase is 8 bits where this renderer
		 * carries 11, the extra three being how stspeech.exe resamples the
		 * ST's ~8.3kHz replay up to 44100 - so the top 8 bits are the ST's
		 * own phase.  The three waves add as bytes and wrap, exactly as the
		 * 68000's ADD.B does, and the result indexes the DAC.
		 */
		int wave = kStWave[r->bankA][phaseA >> 3] +
		           kStWave[r->bankB][phaseB >> 3] +
		           kStWave[r->bankC][phaseC >> 3];
		const unsigned char *vol = kStDacVol[wave & 0xFF];

		/* Channels A and B are always DAC steps. */
		double level = kAyVolume[vol[0]] + kAyVolume[vol[1]];
		double dc;

		if (r->useHiss)
		{
			/*
			 * ophiss: channel C is the PSG's noise generator rather than
			 * the third step of the DAC, which is why the replay writes
			 * only registers 8 and 9 here and leaves 10 alone.  With the
			 * tone disabled the channel puts out its volume while the
			 * noise bit is high and nothing while it is low.
			 */
			r->noisePhase += r->noiseStep;

			while (r->noisePhase >= 1.0)
			{
				r->noisePhase -= 1.0;
				StepNoise(r);
			}

			if (r->lfsr & 1u)
				level += r->hissAmp;
		}
		else
		{
			/* opwaves: all three channels are DAC steps. */
			level += kAyVolume[vol[2]];
		}

		/* The table is upside down - the level falls as the sample rises -
		 * and the output is AC coupled, so negate and block the DC. */
		dc = -level - r->dcIn + ST_DC_POLE * r->dcOut;
		r->dcIn = -level;
		r->dcOut = dc;

		phaseA = (phaseA + r->stepA) & 0x7FF;
		phaseB = (phaseB + r->stepB) & 0x7FF;
		phaseC = (r->stepC + phaseC) & 0x7FF;

		*out++ = ToSampleClamped(dc * ST_LUT_GAIN);
#else
		double formants = g_sine[phaseA] * r->ampA + g_sine[phaseB] * r->ampB +
		                  g_sine[phaseC] * r->ampC;
		double hiss = r->prevOut * r->feedback + r->prevHiss * r->gainPrev +
		              r->gainCur * (double)(int)r->noise;

		phaseA = (phaseA + r->stepA) & 0x7FF;
		phaseB = (phaseB + r->stepB) & 0x7FF;
		phaseC = (r->stepC + phaseC) & 0x7FF;

		*out++ = ToSample(formants + hiss);

		r->prevHiss = (double)(int)r->noise;
		r->noise = r->noise * 3u;
		r->prevOut = hiss;
#endif
	}

	/* Fade the tail of the frame so the next frame's phase restart does not
	 * click.  A frame is always at least ST_SAMPLES_PER_UNIT samples long,
	 * so there are always four to fade. */
	out[-4] = ToSample((double)out[-4] * kFade[0]);
	out[-3] = ToSample((double)out[-3] * kFade[1]);
	out[-2] = ToSample((double)out[-2] * kFade[2]);
	out[-1] = ToSample((double)out[-1] * kFade[3]);

	r->bufLen = (unsigned int)samples;
	r->bufPos = 0;
}

/*
 * Refills r->buf, moving on to the next record or to the trailing silence as
 * needed.  Returns 0 once there is nothing left to generate.
 */
static int NextChunk(StRender *r)
{
	if (r->state != ST_STATE_FRAMES)
		return 0;

	if (r->repeatLeft == 0 && !LoadFrame(r))
	{
		r->state = ST_STATE_TAIL;
		return 0;
	}

	GenerateFrame(r);

	if (--r->repeatLeft == 0)
	{
		r->rec += sizeof(SpeakBuff);

		/* A zero pitch period ends the list. */
		if (!r->rec[0])
			r->state = ST_STATE_TAIL;
	}

	return 1;
}

/* ------------------------------------------------------------------ */

void StRenderInit(StRender *r, const SpeakBuff *list, int repeat)
{
	memset(r, 0, sizeof(*r));

#if !ST_SINE_LUT
	/* The ST's tables are constants; only the sin() one is built. */
	if (!g_tablesBuilt)
	{
		BuildSineTable();
		g_tablesBuilt = 1;
	}
#endif

	r->rec = (const unsigned char *)list;
	r->repeat = (repeat > 0) ? repeat : 1;

	/* The original resets the filter and noise state on entry, so one
	 * utterance never bleeds into the next. */
	r->noise = 0x1234567u;
	r->lfsr = 1u; /* the PSG's LFSR never sits at zero */

#if ST_SINE_LUT
	/*
	 * Start the DC blocker as if the DAC had been sitting at its resting
	 * level, which is what the hardware does before it speaks and is not
	 * zero: a wave sum of 0 still plays at about one unit.  Left at zero the
	 * blocker takes the first sample for a jump of that whole unit, and the
	 * line opens with a thump of more than half of full scale that takes a
	 * fifth of a second to die away.  See docs/clicks.md.
	 */
	r->dcIn = -((double)kAyVolume[kStDacVol[0][0]] +
	            kAyVolume[kStDacVol[0][1]] + kAyVolume[kStDacVol[0][2]]);
#endif

	r->state = (list && r->rec[0]) ? ST_STATE_FRAMES : ST_STATE_TAIL;
	r->tailLeft = ST_TAIL_SAMPLES;
	r->maxSamples = (unsigned long)ST_MAX_SAMPLES;
}

size_t StRenderRead(StRender *r, short *out, size_t maxSamples)
{
	size_t produced = 0;

	while (produced < maxSamples)
	{
		size_t room = maxSamples - produced;
		size_t take;

		if (r->bufPos < r->bufLen)
		{
			take = r->bufLen - r->bufPos;
			if (take > room)
				take = room;

			memcpy(out + produced, r->buf + r->bufPos, take * sizeof(short));
			r->bufPos += (unsigned int)take;
			r->emitted += take;
			produced += take;
			continue;
		}

		if (r->state == ST_STATE_FRAMES)
		{
			if (NextChunk(r))
				continue;
			/* NextChunk moved us on to the tail; fall through. */
		}

		if (r->state == ST_STATE_TAIL)
		{
			/* Trailing silence, clamped to whatever room the original's PCM
			 * area would have had left. */
			unsigned long headroom = r->maxSamples - r->emitted;

			if (r->tailLeft > headroom)
				r->tailLeft = headroom;

			take = (r->tailLeft < room) ? (size_t)r->tailLeft : room;

			if (take)
			{
				memset(out + produced, 0, take * sizeof(short));
				r->tailLeft -= take;
				r->emitted += take;
				produced += take;
			}

			if (r->tailLeft == 0)
				r->state = ST_STATE_END;

			continue;
		}

		break; /* ST_STATE_END */
	}

	return produced;
}

int StRenderDone(const StRender *r)
{
	return r->state == ST_STATE_END && r->bufPos >= r->bufLen;
}

/* ------------------------------------------------------------------ */
/* RIFF WAVE output                                                    */
/* ------------------------------------------------------------------ */

/* 44100Hz 16 bit mono.  Both size fields are patched once the length is
 * known. */
static const unsigned char kWavHeader[44] = {
    'R',  'I',  'F', 'F', 44,  0,  0, 0, 'W', 'A', 'V',
    'E',  'f',  'm', 't', ' ', 16, 0, 0, 0,   1,   0, /* PCM               */
    1,    0,                                          /* mono              */
    0x44, 0xAC, 0,   0,                               /* 44100 samples/sec */
    0x88, 0x58, 1,   0,                               /* 88200 bytes/sec   */
    2,    0,                                          /* block align       */
    16,   0,                                          /* bits per sample   */
    'd',  'a',  't', 'a', 0,   0,  0, 0};

static void PutU32(unsigned char *p, unsigned int v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

int StWriteWav(const char *fileName, const SpeakBuff *list, int repeat)
{
	unsigned char header[44];
	short samples[1024];
	unsigned char bytes[sizeof(samples)];
	StRender r;
	FILE *f;
	unsigned int dataBytes = 0;
	size_t got;

	f = fopen(fileName, "wb");
	if (!f)
		return 0;

	/* Placeholder header; the two size fields are filled in at the end. */
	if (fwrite(kWavHeader, 1, sizeof(kWavHeader), f) != sizeof(kWavHeader))
	{
		fclose(f);
		return 0;
	}

	StRenderInit(&r, list, repeat);

	while ((got = StRenderRead(&r, samples,
	                           sizeof(samples) / sizeof(samples[0]))) != 0)
	{
		size_t i;

		/* Little endian on the wire whatever the host does. */
		for (i = 0; i < got; i++)
		{
			bytes[i * 2] = (unsigned char)((unsigned short)samples[i]);
			bytes[i * 2 + 1] = (unsigned char)((unsigned short)samples[i] >> 8);
		}

		if (fwrite(bytes, 1, got * 2, f) != got * 2)
		{
			fclose(f);
			return 0;
		}

		dataBytes += (unsigned int)(got * 2);
	}

	memcpy(header, kWavHeader, sizeof(header));

	/* The original stores dataBytes + 44 in the RIFF field rather than the
	 * usual dataBytes + 36; kept so the files compare byte for byte. */
	PutU32(header + 4, dataBytes + 44);
	PutU32(header + 40, dataBytes);

	if (fseek(f, 0, SEEK_SET) != 0 ||
	    fwrite(header, 1, sizeof(header), f) != sizeof(header))
	{
		fclose(f);
		return 0;
	}

	fclose(f);
	return 1;
}
