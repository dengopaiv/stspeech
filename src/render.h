/*
 * render.h - turns a speech list into 44100Hz 16 bit mono audio.
 *
 * The renderer is a pull source: initialise a StRender over a speech list and
 * then keep asking it for samples until it runs dry.  Nothing is buffered
 * beyond the frame currently being generated, so an utterance of any length
 * costs the same few kilobytes.
 */

#ifndef RENDER_H
#define RENDER_H

#include "sttypes.h"

#include <stddef.h>

#if __cplusplus
extern "C"
{
#endif

#define ST_SAMPLE_RATE      44100
#define ST_CHANNELS         1
#define ST_SAMPLES_PER_UNIT 6 /* samples per unit of PitchPeriod */

	/*
	 * The most samples one frame can be worth: PitchPeriod is a byte, and
	 * every unit of it is ST_SAMPLES_PER_UNIT samples.  A frame is generated
	 * in one go because its last four samples are faded after the fact, so
	 * this is the size of the renderer's internal buffer.
	 */
#define ST_MAX_FRAME_SAMPLES (255 * ST_SAMPLES_PER_UNIT)

	/*
	 * Renderer state.  Opaque in practice - it is spelt out here only so that
	 * callers can put one on the stack.
	 */
	typedef struct
	{
		const unsigned char *rec; /* current record of the speech list  */
		int repeat;               /* times each frame is emitted        */
		int repeatLeft;           /* repeats of `rec` still to generate */
		int frameSamples;         /* samples in one repeat of `rec`     */

		/* Per-frame values, recomputed whenever a record is loaded. */
		double ampA, ampB, ampC;
		int bankA, bankB, bankC; /* ST wave bank; the amplitude byte is it */
		int stepA, stepB, stepC;
		double feedback, gainCur, gainPrev;

		/* Filter and noise state, carried from one frame to the next. */
		double prevOut, prevHiss;
		unsigned int noise;

		/* The ST's hiss: the PSG's own noise generator on channel C, plus
		 * the DC blocker that stands in for the output's AC coupling. */
		double hissAmp;   /* channel C amplitude while the noise is high */
		double noiseStep; /* LFSR clocks per output sample               */
		double noisePhase;
		unsigned int lfsr; /* 17 bit, taps 0 and 3                        */
		int useHiss;       /* channel C is noise rather than a DAC step   */
		double dcIn, dcOut;

		unsigned long emitted;  /* samples handed out so far      */
		unsigned long tailLeft; /* trailing silence still to come */

		/* Where the utterance is cut off.  StRenderInit sets it to the size
		 * of the original's PCM area; a caller that renders a speech list
		 * it has stretched (stspeech_api.c, for a slower rate) raises it
		 * after StRenderInit and before the first StRenderRead. */
		unsigned long maxSamples;
		int state;

		short buf[ST_MAX_FRAME_SAMPLES];
		unsigned int bufLen, bufPos;
	} StRender;

	/*
	 * Points `r` at `list`.  `repeat` is how many times each frame is
	 * emitted; the original always passes 1.  `list` must stay put until the
	 * renderer has been drained.
	 */
	void StRenderInit(StRender *r, const SpeakBuff *list, int repeat);

	/*
	 * Writes up to `maxSamples` samples to `out` and returns how many it
	 * produced.  A short count means the utterance is over; there is no more
	 * to come and further calls return 0.
	 */
	size_t StRenderRead(StRender *r, short *out, size_t maxSamples);

	/* Non-zero once the renderer has nothing left to give. */
	int StRenderDone(const StRender *r);

	/*
	 * Renders `list` straight to a RIFF WAVE file, streaming as it goes.
	 * Returns 0 on failure.
	 */
	int StWriteWav(const char *fileName, const SpeakBuff *list, int repeat);

#if __cplusplus
}
#endif

#endif /* RENDER_H */
