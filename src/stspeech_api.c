/*
 * stspeech_api.c - the synthesiser as a library.  See stspeech_api.h.
 *
 * Three things happen here that the command line program does not need:
 *
 * 1. Long input is cut into lines the original could have read.
 *
 *    STSPEECH reads one line, at most 255 characters, and if it expands to
 *    more than 256 phonemes (PPL_MAX) the whole line is abandoned.  A screen
 *    reader hands over whole paragraphs, so they are cut first - at the end
 *    of a sentence if possible, at a comma or other mark if not, between
 *    words as a last resort - and every piece is then spoken exactly as the
 *    original would speak it typed on a line of its own: the same rules, the
 *    same melody into its final mark, the same 256 samples of silence after
 *    it.  Text that fits is never cut.  See SayLine.
 *
 * 2. Rate, pitch and inflection, which the original does not have.
 *
 *    One frame of the speech list is one glottal period: its first byte,
 *    PitchPeriod, is at once how long the frame lasts and (because every
 *    frame restarts the oscillators) the pitch of the voice.  The formants
 *    are oscillator steps per sample and do not depend on it.  So:
 *
 *      - pitch and inflection rewrite PitchPeriod once the list is built.
 *        The period is divided by the pitch factor, and its distance from
 *        the resting period 0x42 is first multiplied by the inflection
 *        factor.  The formants stay where they are, as on a real voice.
 *        See Repitch;
 *
 *      - rate, and the duration a pitch change would otherwise cost, are
 *        taken out of the phoneme lengths before the list is built.  A
 *        higher pitch makes every frame shorter, so a phoneme needs more of
 *        them to last as long; a faster rate needs fewer.  Every length in
 *        the phoneme list is multiplied by pitch / rate, rounded with a
 *        running remainder so the total comes out right, and never taken
 *        below one frame - the original's own "<" marker shortens a phoneme
 *        the same way, and a stop's burst is a single frame that must not
 *        disappear at speed.  See ScaleLengths.
 *
 *        (The first version did rate by playing each frame once, twice or
 *        not at all.  That kept the list builder out of it, but at twice the
 *        speed half of all one-frame bursts were simply dropped, so the "t"
 *        of "it" came and went.  docs/nvda-and-gui.md has the comparison.)
 *
 *    At the defaults nothing is scaled and nothing is rewritten: the list
 *    handed to the renderer is the list BuildListSt made, and the audio is
 *    bit for bit what `stspeech -W` writes.  render.c is unchanged except
 *    that its cut-off at the size of STSPEECH.EXE's PCM buffer can be
 *    raised, since a slow rate lengthens a line past it.
 *
 * 3. A queue, so that text, pauses and index marks can be lined up and the
 *    audio pulled out in blocks.  Every line is turned into its speech list
 *    when it is queued - that is cheap - and rendered only as it is read,
 *    so a long queue costs nine bytes a frame and the renderer's one frame
 *    buffer.
 *
 * The phoneme list buffer and the rule matcher are globals in the 1986
 * design, and this file adds one more (g_ppl), so the library is one
 * thread at a time.
 *
 * Added in 2026 by dengopaiv for the NVDA add-on and the GUI; MIT, as the
 * rest of the repository (LICENSE).
 */

#define STSPEECH_API_BUILD
#include "stspeech_api.h"

#include "phonemes.h"
#include "render.h"
#include "speechlist.h"
#include "textrules.h"
#include "version.h"

#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Constants                                                           */
/* ------------------------------------------------------------------ */

/*
 * The longest piece of input handed to the engine as one line.  main.c reads
 * at most 254 characters and convstring keeps at most CONVSTRING_MAX; this
 * stays a little under both.
 */
#define LINE_MAX_CHARS 240

/*
 * Big enough for any line's phoneme text.  The widest expansion in
 * textrules.def is 15 characters for one input character (">" becomes
 * " GREY2TER DHAEN"), and LINE_MAX_CHARS of those is 3600.  speech.c uses
 * 4096 for the same reason.
 */
#define PHO_MAX 4096

/* The resting pitch period, ST_BASE_PITCH in speechlist.c.  The melody is
 * drawn around it, so inflection scales distances from it. */
#define BASE_PERIOD 0x42

/* Bounds on a re-pitched period, in renderer units of 6 samples.  12 is
 * 612Hz; the original's own contour stays well inside this. */
#define MIN_PERIOD 12
#define MAX_PERIOD 255

/*
 * The longest a scaled phoneme may be, in frames.  PPL.length is a signed
 * byte, and ShapePitchBeforeMark adds lengths up in a signed byte as the ST
 * does, so anything near 128 would wrap.  The original's own lengths stay
 * under 40, even stretched by ">" and tweaklength.
 */
#define MAX_LENGTH 100

/* ------------------------------------------------------------------ */
/* The queue                                                           */
/* ------------------------------------------------------------------ */

enum
{
	ITEM_LINE,  /* a speech list to render             */
	ITEM_PAUSE, /* silence                             */
	ITEM_INDEX  /* a mark to report                    */
};

typedef struct Item
{
	struct Item *next;
	int kind;
	SpeakBuff *frames; /* ITEM_LINE; owned                      */
	double volume;     /* ITEM_LINE; the volume when queued      */
	long samples;      /* ITEM_PAUSE; silence still to come      */
	int index;         /* ITEM_INDEX                             */
} Item;

struct StApi
{
	double setting[ST_SET_COUNT];

	Item *head, *tail;

	/* The renderer for the line at the head of the queue, once started. */
	int started;
	StRender render;
};

static const double kDefault[ST_SET_COUNT] = {1.0, 1.0, 1.0, 1.0};
static const double kMin[ST_SET_COUNT] = {0.25, 0.5, 0.0, 0.0};
static const double kMax[ST_SET_COUNT] = {4.0, 2.0, 2.0, 1.0};

/* The working phoneme list, Ppl in speech.c.  PPL_MAX entries are usable;
 * insert() and the terminators reach a little beyond. */
static PPL g_ppl[PPL_MAX * 2];

/* ------------------------------------------------------------------ */

static void Push(StApi *h, Item *it)
{
	it->next = NULL;
	if (h->tail)
		h->tail->next = it;
	else
		h->head = it;
	h->tail = it;
}

static void FreeItem(Item *it)
{
	free(it->frames);
	free(it);
}

static void Pop(StApi *h)
{
	Item *it = h->head;

	if (!it)
		return;

	h->head = it->next;
	if (!h->head)
		h->tail = NULL;

	FreeItem(it);
	h->started = 0;
}

/* ------------------------------------------------------------------ */
/* Rate, pitch and inflection                                          */
/* ------------------------------------------------------------------ */

static int NewPeriod(int period, double pitch, double inflection)
{
	double p = BASE_PERIOD + (period - BASE_PERIOD) * inflection;
	long q = lround(p / pitch);

	if (q < MIN_PERIOD)
		q = MIN_PERIOD;
	if (q > MAX_PERIOD)
		q = MAX_PERIOD;

	return (int)q;
}

/*
 * Rewrites every frame's period for the pitch and inflection, in place.
 * Nothing to do at 1.0 and 1.0.
 */
static void Repitch(SpeakBuff *list, double pitch, double inflection)
{
	SpeakBuff *f;

	if (pitch == 1.0 && inflection == 1.0)
		return;

	for (f = list; f->PitchPeriod; f++)
		f->PitchPeriod =
		    (unsigned char)NewPeriod(f->PitchPeriod, pitch, inflection);
}

/*
 * Multiplies every phoneme length by `scale`, before BuildListSt.  The
 * rounding carries its remainder forward, so the line as a whole is scaled
 * by `scale` even where single phonemes cannot be; a phoneme that had any
 * length keeps at least one frame.  Zero lengths - the blank that seeds a
 * line's first transition, the second halves add_extra inserts before
 * setlength gives them theirs - stay zero.  Nothing to do at 1.0.
 */
static void ScaleLengths(PPL *ppl, double scale)
{
	double owed = 0.0, given = 0.0;

	if (scale == 1.0)
		return;

	for (; ppl->ph >= 0; ppl++)
	{
		long n;

		if (ppl->length <= 0)
			continue;

		owed += ppl->length * scale;
		n = lround(owed - given);
		if (n < 1)
			n = 1;
		if (n > MAX_LENGTH)
			n = MAX_LENGTH;
		given += (double)n;
		ppl->length = (char)n;
	}
}

/* ------------------------------------------------------------------ */
/* Lines                                                               */
/* ------------------------------------------------------------------ */

/* Where SayLine sends a line once it has its phonemes. */
typedef struct
{
	StApi *h;  /* queue the audio here, or NULL      */
	int pho;   /* collect the phoneme text            */
	char *out; /* ...here, at most `cap` bytes; may be NULL to measure */
	int cap;
	int len;   /* full length appended so far        */
	int lines; /* lines produced                     */
	int oom;
} Sink;

static int IsBlank(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' ||
	       c == '\v';
}

static void AppendPho(Sink *s, const char *pho)
{
	size_t n = strlen(pho);
	size_t i;

	/* Like snprintf: count everything, write what fits. */
	if (s->len > 0)
	{
		if (s->len + 1 < s->cap)
			s->out[s->len] = ' ';
		s->len++;
	}

	for (i = 0; i < n; i++, s->len++)
		if (s->len + 1 < s->cap)
			s->out[s->len] = pho[i];

	if (s->cap > 0)
		s->out[(s->len < s->cap) ? s->len : s->cap - 1] = 0;
}

/* Queues a speech list made at the current settings; takes `frames`. */
static void QueueLine(Sink *s, SpeakBuff *frames)
{
	StApi *h = s->h;
	Item *it;

	Repitch(frames, h->setting[ST_SET_PITCH], h->setting[ST_SET_INFLECTION]);

	it = (Item *)calloc(1, sizeof(Item));
	if (!it)
	{
		free(frames);
		s->oom = 1;
		return;
	}

	it->kind = ITEM_LINE;
	it->frames = frames;
	it->volume = h->setting[ST_SET_VOLUME];
	Push(h, it);
}

/*
 * Where to cut text[0..len) so that the first piece is at most `window`
 * characters: just after the last sentence end that has room behind it,
 * failing that the last other mark, failing that the last blank, failing
 * that at the window itself.  Always in 1..window, so both pieces are
 * smaller than the whole.
 */
static int FindCut(const char *text, int len, int window)
{
	int i;

	if (window >= len)
		window = len - 1;

	/* A sentence end followed by a blank. */
	for (i = window; i >= 1; i--)
		if (strchr(".?!;:", text[i - 1]) && IsBlank(text[i]))
			return i;

	/* Any other mark followed by a blank. */
	for (i = window; i >= 1; i--)
		if (strchr(",)]}\"-", text[i - 1]) && IsBlank(text[i]))
			return i;

	/* A blank. */
	for (i = window; i >= 1; i--)
		if (IsBlank(text[i]))
			return i;

	return window;
}

static void SayLine(Sink *s, const char *text, int len, int phonemes);

static void SayCut(Sink *s, const char *text, int len, int window, int phonemes)
{
	int cut = FindCut(text, len, window);

	SayLine(s, text, cut, phonemes);
	SayLine(s, text + cut, len - cut, phonemes);
}

/*
 * Speaks text[0..len) as one line if the engine will take it, and cuts it in
 * two and tries again if it is too long.  Leading and trailing blanks are
 * dropped first, so each piece is what someone would have typed.
 */
static void SayLine(Sink *s, const char *text, int len, int phonemes)
{
	char line[LINE_MAX_CHARS + 1];
	char pho[PHO_MAX];
	int i, rc;

	if (s->oom)
		return;

	while (len > 0 && IsBlank(*text))
		text++, len--;
	while (len > 0 && IsBlank(text[len - 1]))
		len--;
	if (len == 0)
		return;

	if (len > LINE_MAX_CHARS)
	{
		SayCut(s, text, len, LINE_MAX_CHARS, phonemes);
		return;
	}

	/* Control characters inside a line become blanks: main.c never passes
	 * one but a newline, which convstring drops and convert refuses. */
	for (i = 0; i < len; i++)
		line[i] = ((unsigned char)text[i] < 0x20) ? ' ' : text[i];
	line[len] = 0;

	if (phonemes)
		memcpy(pho, line, (size_t)len + 1);
	else
		convstring(line, pho);

	rc = convert(pho, g_ppl);

	if (rc == CONVERT_FULL && len > 1)
	{
		/* More phonemes than BUFFER holds: cut it and try the halves. */
		SayCut(s, text, len, len - 1, phonemes);
		return;
	}

	s->lines++;

	if (s->pho && rc == 0)
		AppendPho(s, pho);

	if (!s->h)
		return;

	if (rc != 0)
	{
		/*
		 * The ST abandons a line with a character it has no phoneme for;
		 * STSPEECH.EXE then plays the empty list, which is its tail of
		 * silence.  Do the same.
		 */
		SpeakBuff *none = (SpeakBuff *)calloc(1, sizeof(SpeakBuff));

		if (!none)
		{
			s->oom = 1;
			return;
		}
		QueueLine(s, none);
		return;
	}

	/* The passes, in SPEAK's order - see speech.c. */
	dotrans(g_ppl);
	setpitch(g_ppl);
	add_extra(g_ppl);
	setlength(g_ppl);
	tweaklength(g_ppl);

	/* Rate, and the time a pitch change takes or gives: see the top. */
	ScaleLengths(g_ppl,
	             s->h->setting[ST_SET_PITCH] / s->h->setting[ST_SET_RATE]);

	{
		SpeakBuff *frames = BuildListSt(g_ppl, Phoneme);

		if (!frames)
		{
			s->oom = 1;
			return;
		}
		QueueLine(s, frames);
	}
}

static int Say(StApi *h, const char *text, int phonemes)
{
	Sink s;

	if (!h || !text)
		return -1;

	memset(&s, 0, sizeof(s));
	s.h = h;
	SayLine(&s, text, (int)strlen(text), phonemes);

	return s.oom ? -1 : s.lines;
}

/* ------------------------------------------------------------------ */
/* The API                                                             */
/* ------------------------------------------------------------------ */

ST_API int st_api_version(void)
{
	return ST_API_VERSION;
}

ST_API const char *st_api_engine_version(void)
{
	return ST_VERSION;
}

ST_API int st_api_sample_rate(void)
{
	return ST_SAMPLE_RATE;
}

ST_API StApi *st_api_create(void)
{
	StApi *h = (StApi *)calloc(1, sizeof(StApi));
	int i;

	if (!h)
		return NULL;

	for (i = 0; i < ST_SET_COUNT; i++)
		h->setting[i] = kDefault[i];

	return h;
}

ST_API void st_api_destroy(StApi *h)
{
	if (!h)
		return;

	st_api_cancel(h);
	free(h);
}

ST_API int st_api_set(StApi *h, int setting, double value)
{
	if (!h || setting < 0 || setting >= ST_SET_COUNT)
		return -1;

	if (!(value == value)) /* NaN */
		value = kDefault[setting];
	if (value < kMin[setting])
		value = kMin[setting];
	if (value > kMax[setting])
		value = kMax[setting];

	h->setting[setting] = value;
	return 0;
}

ST_API double st_api_get(const StApi *h, int setting)
{
	if (!h || setting < 0 || setting >= ST_SET_COUNT)
		return 0.0;

	return h->setting[setting];
}

ST_API int st_api_text(StApi *h, const char *text)
{
	return Say(h, text, 0);
}

ST_API int st_api_phonemes(StApi *h, const char *phonemes)
{
	return Say(h, phonemes, 1);
}

ST_API int st_api_pause(StApi *h, int ms)
{
	Item *it;

	if (!h)
		return -1;
	if (ms <= 0)
		return 0;

	it = (Item *)calloc(1, sizeof(Item));
	if (!it)
		return -1;

	it->kind = ITEM_PAUSE;
	it->samples = (long)((double)ms * ST_SAMPLE_RATE / 1000.0 + 0.5);
	Push(h, it);
	return 0;
}

ST_API int st_api_index(StApi *h, int index)
{
	Item *it;

	if (!h || index < 0)
		return -1;

	it = (Item *)calloc(1, sizeof(Item));
	if (!it)
		return -1;

	it->kind = ITEM_INDEX;
	it->index = index;
	Push(h, it);
	return 0;
}

ST_API void st_api_cancel(StApi *h)
{
	if (!h)
		return;

	while (h->head)
		Pop(h);
}

static void ApplyVolume(short *pcm, size_t n, double volume)
{
	size_t i;

	if (volume >= 1.0)
		return;

	for (i = 0; i < n; i++)
		pcm[i] = (short)lround(pcm[i] * volume);
}

ST_API int st_api_render(StApi *h, short *out, int max, int *index)
{
	int produced = 0;

	if (index)
		*index = -1;
	if (!h || !out || max <= 0)
		return 0;

	while (produced < max && h->head)
	{
		Item *it = h->head;
		int room = max - produced;

		switch (it->kind)
		{
			case ITEM_LINE:
			{
				size_t n;

				if (!h->started)
				{
					StRenderInit(&h->render, it->frames, 1);
					/* Lines are already short; a slow rate may still take
					 * one past STSPEECH.EXE's buffer, which is not the
					 * ST's limit and should not cut the voice off. */
					h->render.maxSamples = ULONG_MAX;
					h->started = 1;
				}

				n = StRenderRead(&h->render, out + produced, (size_t)room);
				ApplyVolume(out + produced, n, it->volume);
				produced += (int)n;

				if (StRenderDone(&h->render) || n == 0)
					Pop(h);
				break;
			}

			case ITEM_PAUSE:
			{
				long take = (it->samples < room) ? it->samples : room;

				memset(out + produced, 0, (size_t)take * sizeof(short));
				produced += (int)take;
				it->samples -= take;

				if (it->samples <= 0)
					Pop(h);
				break;
			}

			case ITEM_INDEX:
			default:
			{
				int mark = it->index;

				Pop(h);
				if (index)
				{
					*index = mark;
					return produced;
				}
				break;
			}
		}
	}

	return produced;
}

ST_API int st_api_to_phonemes(const char *text, char *out, int cap)
{
	Sink s;

	if (!text)
		return -1;

	memset(&s, 0, sizeof(s));
	s.pho = 1;
	s.out = out;
	s.cap = (out && cap > 0) ? cap : 0;
	if (s.cap)
		out[0] = 0;

	SayLine(&s, text, (int)strlen(text), 0);

	return s.len;
}
