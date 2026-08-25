/*
 * audio.c - playback of a speech list through SDL2.
 *
 * The original STSPEECH.EXE renders the whole utterance into an 860KB buffer
 * and hands it to PlaySoundA(buffer, 0, SND_MEMORY), which blocks until the
 * sample has finished.  This does the same job by pulling samples out of the
 * renderer from SDL's audio callback, so nothing bigger than one callback's
 * worth of audio is ever in memory, and it still blocks until the utterance
 * has been heard.
 *
 * The device is opened once and reused; opening it per line would add the
 * device start-up latency to the front of every utterance.
 */

#include "audio.h"

#include "render.h"

/* We keep our own main(), so SDL must not redefine it. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <stdio.h>
#include <string.h>

/* Frames per callback.  A power of two, and small enough that the tail of an
 * utterance is not padded by much. */
#define ST_AUDIO_FRAMES 1024

/* Silence fed after the renderer runs dry before playback is called done, so
 * that what SDL has already buffered has actually reached the speakers.
 * SDL's own buffer is at most a couple of callbacks deep. */
#define ST_DRAIN_FRAMES (ST_AUDIO_FRAMES * 4)

static SDL_AudioDeviceID g_device;
static SDL_sem *g_finished;
static int g_deviceFailed;

/*
 * Shared with the callback thread.  The main thread only touches these while
 * the device is paused, and SDL_PauseAudioDevice is a full barrier either
 * way, so no further locking is needed.
 */
static StRender g_render;
static int g_drained;   /* frames of silence fed since the renderer ran dry */
static int g_signalled; /* the semaphore has been posted for this utterance */

/* ------------------------------------------------------------------ */

static void SDLCALL AudioCallback(void *userData, Uint8 *stream, int len)
{
	short *out = (short *)stream;
	int frames = len / (int)sizeof(short);
	size_t got;

	(void)userData;

	got = StRenderRead(&g_render, out, (size_t)frames);

	if ((int)got >= frames)
		return;

	/* Out of audio: pad with silence and, once enough of it has gone by for
	 * the real samples to have been played, release StPlayList. */
	memset(out + got, 0, ((size_t)frames - got) * sizeof(short));

	g_drained += frames - (int)got;

	if (!g_signalled && g_drained >= ST_DRAIN_FRAMES)
	{
		g_signalled = 1;
		SDL_SemPost(g_finished);
	}
}

/* ------------------------------------------------------------------ */

static int OpenDevice(void)
{
	SDL_AudioSpec want, have;

	if (g_device)
		return 1;

	if (g_deviceFailed)
		return 0;

	SDL_SetMainReady();

	if (SDL_Init(SDL_INIT_AUDIO) != 0)
	{
		fprintf(stderr, "stspeech: SDL audio unavailable (%s)\n",
		        SDL_GetError());
		g_deviceFailed = 1;
		return 0;
	}

	g_finished = SDL_CreateSemaphore(0);
	if (!g_finished)
	{
		fprintf(stderr, "stspeech: %s\n", SDL_GetError());
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		g_deviceFailed = 1;
		return 0;
	}

	SDL_zero(want);
	want.freq = ST_SAMPLE_RATE;
	want.format = AUDIO_S16SYS;
	want.channels = ST_CHANNELS;
	want.samples = ST_AUDIO_FRAMES;
	want.callback = AudioCallback;

	/*
	 * No allowed changes: SDL converts to whatever the device really wants,
	 * so the callback always sees 44100Hz 16 bit mono and the renderer never
	 * has to care what the hardware is.
	 */
	g_device = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);

	if (!g_device)
	{
		fprintf(stderr, "stspeech: no audio output device (%s)\n",
		        SDL_GetError());
		SDL_DestroySemaphore(g_finished);
		g_finished = NULL;
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		g_deviceFailed = 1;
		return 0;
	}

	return 1;
}

int StPlayList(const SpeakBuff *list, int repeat)
{
	if (!OpenDevice())
		return 0;

	StRenderInit(&g_render, list, repeat);
	g_drained = 0;
	g_signalled = 0;

	SDL_PauseAudioDevice(g_device, 0);
	SDL_SemWait(g_finished);
	SDL_PauseAudioDevice(g_device, 1);

	return 1;
}

void StAudioShutdown(void)
{
	if (g_device)
	{
		SDL_CloseAudioDevice(g_device);
		g_device = 0;
	}

	if (g_finished)
	{
		SDL_DestroySemaphore(g_finished);
		g_finished = NULL;
	}

	if (SDL_WasInit(SDL_INIT_AUDIO))
		SDL_QuitSubSystem(SDL_INIT_AUDIO);

	SDL_Quit();
}
