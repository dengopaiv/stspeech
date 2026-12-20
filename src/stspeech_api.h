/*
 * stspeech_api.h - the synthesiser as a library, for front ends that are not
 * the command line: the GUI in gui-native/ and the NVDA add-on in nvda/.
 *
 * The command line program says one line and plays it.  A screen reader needs
 * more than that: text arriving in pieces with index marks between them,
 * audio it can pull in small blocks and throw away half way through, and the
 * usual rate, pitch, inflection and volume.  This header provides that over
 * the unchanged pipeline:
 *
 *   textrules.c -> phonemes.c -> speechlist.c -> [this file] -> render.c
 *
 * The bracketed step is the only new signal processing, and it is a no-op at
 * the defaults: with every setting at its default the samples that come out
 * of st_api_render are the samples `stspeech -W` writes, byte for byte.
 * tools/test_api.py checks exactly that.  How rate, pitch and inflection are
 * done without touching the renderer is explained in stspeech_api.c and in
 * docs/nvda-and-gui.md.
 *
 * Usage, all on one thread:
 *
 *   StApi *h = st_api_create();
 *   st_api_set(h, ST_SET_RATE, 1.5);     settings apply to what is queued
 *   st_api_text(h, "Hello world.");      after them
 *   st_api_index(h, 1);
 *   st_api_text(h, "Goodbye.");
 *   while ((n = st_api_render(h, buf, 1024, &index)) > 0 || index >= 0)
 *       ...play n samples, then report index if it is >= 0...
 *   st_api_destroy(h);
 *
 * The 1986 engine keeps its working state in globals (the phoneme list, the
 * rule cursor), so the library is NOT reentrant: one thread at a time, across
 * all handles.  The add-on and the GUI each drive it from a single thread.
 *
 * Output is always 44100Hz, 16 bit signed, mono, native byte order.
 *
 * Copyright 2026 Ben Baker (the engine).  This file and stspeech_api.c were
 * added in 2026 by dengopaiv for the NVDA add-on and the GUI, and are under
 * the same MIT licence as the rest of the repository (LICENSE).
 */

#ifndef STSPEECH_API_H
#define STSPEECH_API_H

#include <stddef.h>

#if defined(_WIN32) && defined(STSPEECH_API_BUILD)
#define ST_API __declspec(dllexport)
#elif defined(_WIN32) && defined(STSPEECH_API_DLL)
#define ST_API __declspec(dllimport)
#elif defined(__GNUC__)
#define ST_API __attribute__((visibility("default")))
#else
#define ST_API
#endif

#ifdef __cplusplus
extern "C"
{
#endif

	/* Raised whenever a function's meaning changes or one is removed. */
#define ST_API_VERSION 1

	typedef struct StApi StApi;

	/* The settings.  Each is a double; the defaults reproduce the original. */
	enum
	{
		/* Speaking rate as a multiple of the original's: 2.0 is twice as
		 * fast.  0.25 .. 4.0, default 1.0. */
		ST_SET_RATE = 0,

		/* Voice pitch as a multiple of the original's: 2.0 is an octave up.
		 * 0.5 .. 2.0, default 1.0. */
		ST_SET_PITCH,

		/* How far the melody moves away from the resting pitch, as a
		 * multiple of the original's: 0.0 is a monotone, 2.0 doubles every
		 * rise and fall.  0.0 .. 2.0, default 1.0. */
		ST_SET_INFLECTION,

		/* Output gain.  0.0 .. 1.0, default 1.0. */
		ST_SET_VOLUME,

		ST_SET_COUNT
	};

	/* ST_API_VERSION of the library actually loaded. */
	ST_API int st_api_version(void);

	/* ST_VERSION of the engine, "1.0.0" and so on. */
	ST_API const char *st_api_engine_version(void);

	/* Always 44100. */
	ST_API int st_api_sample_rate(void);

	/* NULL if out of memory. */
	ST_API StApi *st_api_create(void);
	ST_API void st_api_destroy(StApi *h);

	/*
	 * Changes a setting for everything queued after this call; what is
	 * already queued keeps the settings it was queued with.  Out of range
	 * values are clamped.  Returns 0, or -1 for an unknown setting.
	 */
	ST_API int st_api_set(StApi *h, int setting, double value);
	ST_API double st_api_get(const StApi *h, int setting);

	/*
	 * Queues English text.  Returns the number of lines it was spoken as
	 * (see below), 0 if there was nothing to say, or -1 if out of memory.
	 *
	 * The original reads one line of at most 255 characters and abandons it
	 * outright - silence - if it expands to more than 256 phonemes.  Text
	 * that would not fit is therefore cut into lines before it reaches the
	 * engine: at the end of a sentence if there is one, otherwise at a comma
	 * or other mark, otherwise between words.  Each line is spoken exactly as
	 * the original would speak it on its own, so text that fits in one line
	 * is not cut at all.
	 */
	ST_API int st_api_text(StApi *h, const char *text);

	/*
	 * Queues phoneme text, as typed after "." on the command line: "/HEHLOW
	 * WERLD."  Long input is cut the same way as text.  A line containing
	 * something that is not a phoneme is abandoned, as the original does,
	 * and comes out as the usual short tail of silence.
	 */
	ST_API int st_api_phonemes(StApi *h, const char *phonemes);

	/* Queues `ms` milliseconds of silence. */
	ST_API int st_api_pause(StApi *h, int ms);

	/* Queues an index mark, reported by st_api_render when it is reached.
	 * Negative values are not allowed. */
	ST_API int st_api_index(StApi *h, int index);

	/* Throws away everything queued and anything half rendered. */
	ST_API void st_api_cancel(StApi *h);

	/*
	 * Renders up to `max` samples of what is queued into `out` and returns
	 * how many it wrote.  Stops early at an index mark: the samples returned
	 * are the ones before it, and *index is set to the mark (otherwise -1).
	 * Returns 0 with *index == -1 once the queue is empty.  `index` may be
	 * NULL, in which case marks are skipped silently.
	 */
	ST_API int st_api_render(StApi *h, short *out, int max, int *index);

	/*
	 * English text to phoneme text, exactly as the engine converts it (the
	 * command line prints the same string after speaking).  Writes at most
	 * `cap` bytes including the terminator and returns the full length,
	 * like snprintf.  Long text is cut into lines as st_api_text does and
	 * the lines are joined with a space.
	 */
	ST_API int st_api_to_phonemes(const char *text, char *out, int cap);

	/*
	 * Free-standing numbers in `text` written out as English words, for
	 * whoever would rather hear "one thousand nine hundred and eighty six"
	 * than the original's "one nine eight six".  Nothing calls this by
	 * itself; pass the result to st_api_text.  Returns like snprintf, as
	 * above.  See stspeech_numbers.c for what counts as a number.
	 */
	ST_API int st_api_expand_numbers(const char *text, char *out, int cap);

#ifdef __cplusplus
}
#endif

#endif /* STSPEECH_API_H */
