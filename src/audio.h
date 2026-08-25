/*
 * audio.h - playback of a speech list through SDL2.
 */

#ifndef AUDIO_H
#define AUDIO_H

#include "sttypes.h"

#if __cplusplus
extern "C"
{
#endif

	/*
	 * Renders `list` and plays it, returning once it has been heard - the
	 * same way STSPEECH.EXE's PlaySound(SND_MEMORY|SND_SYNC) does.
	 *
	 * The audio is generated as the sound card asks for it rather than up
	 * front, so an utterance costs a few kilobytes however long it is.
	 * `repeat` is passed through to the renderer; the original uses 1.
	 *
	 * Returns 0 if there is no audio device, having warned once on stderr.
	 * The rest of the program carries on regardless, which is what makes -W
	 * useful on a machine with no sound.
	 */
	int StPlayList(const SpeakBuff *list, int repeat);

	/* Closes the device and shuts SDL down.  Safe to call unconditionally. */
	void StAudioShutdown(void);

#if __cplusplus
}
#endif

#endif /* AUDIO_H */
