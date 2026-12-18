/*
 * phonemes.h - phoneme text -> phoneme list, and the passes over that list.
 *
 * The stages run in this order, which is the order SPEAK uses on the ST:
 *
 *   convert       phoneme text -> PPL entries
 *   dotrans       context sensitive substitutions (L -> LX, dual phonemes)
 *   setpitch      carry a stress marker back onto the preceding consonant
 *   add_extra     insert the second half of a joined phoneme
 *   setlength     give every entry its duration
 *   tweaklength   stretch the run in front of a punctuation mark
 */

#ifndef PHONEMES_H
#define PHONEMES_H

#include "sttypes.h"

/*
 * A dual phoneme entry, overlaid on a PHONEME slot: the entries past
 * max_punc expand into the pair of phonemes named here.
 */
typedef struct
{
	char pad1[4];
	short p1, p2; /* the two replacement phonemes */
	char pad[26];
} PHDUAL;

/* PHONEME.attr bits. */
#define JOINED    0x80 /* phoneme is joined to the next one */
#define VOICED    0x40
#define FRICATIVE 0x20

/*
 * Size of the ST's BUFFER, in PPL entries.  convert() abandons the line when
 * it fills, so nothing downstream ever sees more than this.
 */
#define PPL_MAX 256

/* Last usable PPL slot; insert() shifts down from here. */
extern PPL *Maxppl;

/* The phoneme table, built from phonemes.def. */
extern PHONEME Phoneme[];

/*
 * Returns 0 on success, non-zero if the line cannot be spoken:
 * CONVERT_FULL if it was abandoned because BUFFER filled up, another
 * negative value for a character with no phoneme or a misplaced marker.
 */
#define CONVERT_FULL (-4)

int convert(char *in, PPL *buffer);

void dotrans(PPL *buffer);
void setpitch(PPL *buffer);
void add_extra(PPL *buffer);
void setlength(PPL *buffer);
void tweaklength(PPL *buffer);

void insert(PPL *ppl, short ph, char rate, char length);

#endif /* PHONEMES_H */
