/*
 * speech.h - the top level pipeline.
 */

#ifndef SPEECH_H
#define SPEECH_H

/*
 * Says one line.  The stages are:
 *
 *   textrules.c   English text  -> phoneme text
 *   phonemes.c    phoneme text  -> phoneme list, then five passes over it
 *   stspeechlist  phoneme list  -> speech list (per-frame parameters)
 *   render.c      speech list   -> 44100Hz PCM
 *   audio.c       PCM           -> the speakers
 *
 * Blocks until playback has finished, as the original does.
 */
void txt2sp(char *txt);

/* Set by -W on the command line: also write the audio to Stspeech.wav. */
extern int gSaveWav;

#endif /* SPEECH_H */
