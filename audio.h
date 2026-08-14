/*
 * audio.h - playback of the rendered RIFF WAVE image.
 */

#ifndef AUDIO_H
#define AUDIO_H

#if __cplusplus
extern "C"
{
#endif

	/*
	 * Plays an in-memory RIFF WAVE image and returns once it has finished, the
	 * same way STSPEECH.EXE does.
	 *
	 * Windows uses PlaySound with SND_MEMORY, Linux uses ALSA when the project
	 * was built with it, and everything else hands the image to the system's
	 * WAV player.
	 */
	void StPlayWav(const unsigned char *wav, unsigned int size);

#if __cplusplus
}
#endif

#endif /* AUDIO_H */
