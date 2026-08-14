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
 *   - 256 samples of silence are appended after the last frame.
 *
 * The cycle accurate PSG emulation lives in 68k/stpsgreplay.cpp and is a
 * better model of real hardware, but it does not sound like STSPEECH.EXE.
 */

#include "render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Constants, all lifted from the binary                              */
/* ------------------------------------------------------------------ */

#define ST_SAMPLE_RATE      44100
#define ST_SINE_SIZE        2048 /* entries in the oscillator table       */
#define ST_SAMPLES_PER_UNIT 6    /* samples per unit of PitchPeriod       */
#define ST_TAIL_SAMPLES     256  /* silence appended after the last frame */

/* Size of the original's PCM area, 0x5A3EFC - 0x4CC9AC bytes. */
#define ST_MAX_SAMPLES 440744

/* AY-3-8910 logarithmic volume table, 3dB per step (flt_466060). */
static const float kAyVolume[16] = {
    0.0f,   0.01125f, 0.016f, 0.0225f, 0.032f, 0.045f, 0.0625f, 0.09f,
    0.125f, 0.18f,    0.25f,  0.35f,   0.5f,   0.7f,   1.0f,    1.0f};

/* pi/1024, one step of a 2048 entry sine table (flt_5A8018). */
static const float kPhaseStep = 3.14159274101257324f / 1024.0f;

static const double kSinePeak = 500.0;   /* dbl_5A8010 */
static const double kHissScale = 8.0e-7; /* dbl_5A8030 */

/* Fade applied to the last four samples of every frame. */
static const double kFade[4] = {0.8, 0.6, 0.4, 0.2};

/* Above this hiss frequency the noise gets a one pole low pass. */
static const double kHissSplit = 8.0;

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static float g_sine[ST_SINE_SIZE];
static int g_sineBuilt;

/* RIFF WAVE header, 44100Hz 16 bit mono.  Both size fields are patched in
 * once the length is known. */
static unsigned char g_wav[44 + ST_MAX_SAMPLES * 2] = {
    'R',  'I',  'F', 'F', 44,  0,  0, 0, 'W', 'A', 'V',
    'E',  'f',  'm', 't', ' ', 16, 0, 0, 0,   1,   0, /* PCM               */
    1,    0,                                          /* mono              */
    0x44, 0xAC, 0,   0,                               /* 44100 samples/sec */
    0x88, 0x58, 1,   0,                               /* 88200 bytes/sec   */
    2,    0,                                          /* block align       */
    16,   0,                                          /* bits per sample   */
    'd',  'a',  't', 'a', 0,   0,  0, 0};

#define ST_PCM ((short *)(g_wav + 44))

static unsigned int g_wavSize = 44;

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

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

	g_sineBuilt = 1;
}

/* Truncates towards zero and keeps the low 16 bits, as the original does. */
static short ToSample(double v)
{
	return (short)(int)v;
}

/* Patches the RIFF and data chunk sizes. */
static void PatchWavHeader(unsigned int dataBytes)
{
	/* The original stores dataBytes + 44 in the RIFF field rather than the
	 * usual dataBytes + 36; kept so the files compare byte for byte. */
	unsigned int riffSize = dataBytes + 44;

	g_wav[4] = (unsigned char)riffSize;
	g_wav[5] = (unsigned char)(riffSize >> 8);
	g_wav[6] = (unsigned char)(riffSize >> 16);
	g_wav[7] = (unsigned char)(riffSize >> 24);

	g_wav[40] = (unsigned char)dataBytes;
	g_wav[41] = (unsigned char)(dataBytes >> 8);
	g_wav[42] = (unsigned char)(dataBytes >> 16);
	g_wav[43] = (unsigned char)(dataBytes >> 24);
}

/* ------------------------------------------------------------------ */

void StRenderList(const SpeakBuff *list, int repeat)
{
	const unsigned char *rec = (const unsigned char *)list;
	short *out = ST_PCM;
	short *end = ST_PCM + ST_MAX_SAMPLES;
	short *tail;

	/* Filter and noise state.  The original resets all three on entry, so
	 * one utterance never bleeds into the next. */
	double prevOut = 0.0;
	double prevHiss = 0.0;
	unsigned int noise = 0x1234567u;

	if (!g_sineBuilt)
		BuildSineTable();

	if (rec[0])
	{
		for (;;)
		{
			int samples = ST_SAMPLES_PER_UNIT * rec[0];

			double hissLevel, hissFreq, ampA, ampB, ampC;
			double feedback, gain, gainCur, gainPrev, tapCur, tapPrev;
			int stepA, stepB, stepC;
			int r;

			/* Stop before running past the end of the PCM area. */
			if (out + (long)samples * repeat >= end)
				break;

			hissLevel = kAyVolume[rec[1] & 0x0F];
			hissFreq = (double)rec[2];

			stepA = (rec[3] >> 1) + rec[3];
			ampA = (double)rec[4];
			stepB = (rec[5] >> 1) + rec[5];
			ampB = (double)rec[6];
			stepC = (rec[7] >> 1) + rec[7];
			ampC = (double)rec[8];

			/*
			 * Hiss colouring.  Low frequencies give a two tap FIR that
			 * sweeps from high pass to flat; high ones give a one pole low
			 * pass whose feedback rises with the frequency.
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
			gainCur = tapCur * gain;
			gainPrev = gain * tapPrev;

			for (r = 0; r < repeat; r++)
			{
				/* Phases restart every frame - this is the glottal pulse,
				 * one frame being one pitch period. */
				int phaseA = 0, phaseB = 0, phaseC = 0;
				int n;

				for (n = 0; n < samples; n++)
				{
					double formants = g_sine[phaseA] * ampA +
					                  g_sine[phaseB] * ampB +
					                  g_sine[phaseC] * ampC;
					double hiss = prevOut * feedback + prevHiss * gainPrev +
					              gainCur * (double)(int)noise;

					phaseA = (phaseA + stepA) & 0x7FF;
					phaseB = (phaseB + stepB) & 0x7FF;
					phaseC = (stepC + phaseC) & 0x7FF;

					*out++ = ToSample(formants + hiss);

					prevHiss = (double)(int)noise;
					noise = noise * 3u;
					prevOut = hiss;
				}

				/* Fade the tail of the frame so the next frame's phase
				 * restart does not click. */
				out[-4] = ToSample((double)out[-4] * kFade[0]);
				out[-3] = ToSample((double)out[-3] * kFade[1]);
				out[-2] = ToSample((double)out[-2] * kFade[2]);
				out[-1] = ToSample((double)out[-1] * kFade[3]);
			}

			rec += sizeof(SpeakBuff);

			/* A zero pitch period ends the list. */
			if (!rec[0])
				break;
		}
	}

	/* Trailing silence, clamped to whatever room is left. */
	tail = out + ST_TAIL_SAMPLES;
	if (tail > end)
		tail = end;
	while (out < tail)
		*out++ = 0;

	g_wavSize = 44 + (unsigned int)(out - ST_PCM) * 2;
	PatchWavHeader(g_wavSize - 44);
}

const unsigned char *StGetWav(void)
{
	return g_wav;
}

unsigned int StGetWavSize(void)
{
	return g_wavSize;
}

int StWriteWav(const char *fileName)
{
	FILE *f = fopen(fileName, "wb");

	if (!f)
		return 0;

	fwrite(g_wav, 1, g_wavSize, f);
	fclose(f);
	return 1;
}
