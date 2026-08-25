/*
 * speechlist.h - phoneme list -> speech list.
 */

#ifndef SPEECHLIST_H
#define SPEECHLIST_H

#include "phonemes.h"

/*
 * Expands the phoneme list into per-frame synthesiser parameters and returns
 * the speech list, which the caller owns and frees.  Returns NULL if it could
 * not be allocated.  The list is terminated by a frame with a zero pitch
 * period, so the renderer needs no length alongside it.
 *
 * Note that pplBuffer is modified in place: the .ph fields are rewritten
 * from phoneme indices to byte offsets into Phoneme[], which is how the
 * assembler addresses them throughout.
 */
SpeakBuff *BuildListSt(PPL pplBuffer[], PHONEME Phoneme[]);

#endif /* SPEECHLIST_H */
