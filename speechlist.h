/*
 * speechlist.h - phoneme list -> speech list.
 */

#ifndef SPEECHLIST_H
#define SPEECHLIST_H

#include "phonemes.h"

/*
 * Expands the phoneme list into per-frame synthesiser parameters and hands
 * the result to the renderer.
 *
 * Note that pplBuffer is modified in place: the .ph fields are rewritten
 * from phoneme indices to byte offsets into Phoneme[], which is how the
 * assembler addresses them throughout.
 */
void BuildListSt(PPL pplBuffer[], PHONEME Phoneme[]);

#endif /* SPEECHLIST_H */
