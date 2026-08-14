/*
 * render.h - turns a speech list into 44100Hz 16 bit mono audio.
 */

#ifndef RENDER_H
#define RENDER_H

#include "sttypes.h"

#if __cplusplus
extern "C"
{
#endif

	/*
	 * Renders `list` into an in-memory RIFF WAVE image.  `repeat` is how many
	 * times each frame is emitted; the original always passes 1.
	 */
	void StRenderList(const SpeakBuff *list, int repeat);

	/* The rendered image, header included.  Valid after StRenderList. */
	const unsigned char *StGetWav(void);
	unsigned int StGetWavSize(void);

	/* Writes the rendered image to disk.  Returns 0 on failure. */
	int StWriteWav(const char *fileName);

#if __cplusplus
}
#endif

#endif /* RENDER_H */
