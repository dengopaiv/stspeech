/*
 * audio.c - playback of the rendered RIFF WAVE image.
 *
 * The original STSPEECH.EXE calls PlaySoundA(buffer, 0, SND_MEMORY), which
 * blocks until the sample has finished.  That is what the Windows path does
 * here; the other backends block in the same way so the program behaves
 * identically everywhere.
 */

#include "audio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Offset of the PCM data within the image written by render.c. */
#define WAV_HEADER_BYTES 44

/* ------------------------------------------------------------------ */
#if defined(_WIN32)

#include <windows.h>

#include <mmsystem.h>

#if defined(_MSC_VER)
#pragma comment(lib, "winmm.lib")
#endif

void StPlayWav(const unsigned char *wav, unsigned int size)
{
	(void)size; /* PlaySound reads the length from the RIFF header. */

	if (!wav)
		return;

	PlaySoundA((LPCSTR)wav, NULL, SND_MEMORY | SND_SYNC);
}

/* ------------------------------------------------------------------ */
#elif defined(ST_USE_ALSA)

#include <alsa/asoundlib.h>

void StPlayWav(const unsigned char *wav, unsigned int size)
{
	snd_pcm_t *pcm = NULL;
	const short *samples;
	snd_pcm_uframes_t frames;

	if (!wav || size <= WAV_HEADER_BYTES)
		return;

	samples = (const short *)(wav + WAV_HEADER_BYTES);
	frames = (size - WAV_HEADER_BYTES) / 2;

	if (snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0) < 0)
		return;

	if (snd_pcm_set_params(pcm, SND_PCM_FORMAT_S16_LE,
	                       SND_PCM_ACCESS_RW_INTERLEAVED, 1, 44100, 1,
	                       500000) == 0)
	{
		snd_pcm_sframes_t written = snd_pcm_writei(pcm, samples, frames);

		if (written < 0)
			snd_pcm_recover(pcm, (int)written, 0);
		else
			snd_pcm_drain(pcm);
	}

	snd_pcm_close(pcm);
}

/* ------------------------------------------------------------------ */
#else

/*
 * Portable fallback: write the image to a temporary file and hand it to
 * whichever player the system has.  Used on macOS, and on Linux when the
 * project was built without ALSA.
 */

#include <unistd.h>

static const char *const kPlayers[] = {
#if defined(__APPLE__)
    "afplay",
#endif
    "aplay -q", "paplay", "play -q", NULL};

void StPlayWav(const unsigned char *wav, unsigned int size)
{
	char path[512];
	const char *const *player;
	const char *tmpDir = getenv("TMPDIR");
	FILE *f;
	int fd;

	if (!wav || size <= WAV_HEADER_BYTES)
		return;

	snprintf(path, sizeof(path), "%s/stspeech-XXXXXX.wav",
	         (tmpDir && *tmpDir) ? tmpDir : "/tmp");

	fd = mkstemps(path, 4);
	if (fd < 0)
		return;

	f = fdopen(fd, "wb");
	if (!f)
	{
		close(fd);
		remove(path);
		return;
	}

	fwrite(wav, 1, size, f);
	fclose(f);

	for (player = kPlayers; *player; player++)
	{
		char cmd[sizeof(path) + 64];

		snprintf(cmd, sizeof(cmd), "%s \"%s\" 2>/dev/null", *player, path);

		if (system(cmd) == 0)
			break;
	}

	remove(path);
}

#endif
