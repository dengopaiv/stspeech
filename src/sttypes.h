/*
 * sttypes.h - the data structures the Atari ST speech program works with.
 *
 * Field offsets matter: the transcription in stspeechlist.cpp indexes these
 * the same way the assembler does, and render.c walks SpeakBuff as a raw
 * 9 byte record.  Do not reorder or repack anything here.
 */

#ifndef ST_TYPES_H
#define ST_TYPES_H

#include "stplatform.h"

/*
 * One entry of the phoneme list the front end builds - the "PPL" buffer,
 * BUFFER in the assembler.  4 bytes each.
 */
typedef struct
{
	short ph;    /* 0; byte offset into Phoneme[], or -1 to end the list */
	char rate;   /* 2; stress / speed marker from the input text         */
	char length; /* 3; duration in replay frames                         */
} PPL;

/*
 * One phoneme's acoustic definition, 34 bytes, as laid out in phonemes.def.
 * f1/f2/f3 are the three formants, "cont" values are the fixed contribution
 * at a phoneme boundary and "trans" values are transition times.
 */
typedef struct
{
	char pho[2]; /* 0;  phoneme text, e.g. "EH"; pho[1]==' ' if single */

	char stress_len, /* 2;  length when stressed        */
	    norm_len;    /* 3;  length unstressed           */

	short f1,   /* 4;  f1 frequency, must stay on an even offset */
	    f1cont, /* 6;  f1 fixed contribution at the boundary     */
	    f2,     /* 8;  f2 frequency                              */
	    f2cont, /* 10; f2 fixed contribution                     */
	    f3,     /* 12; f3 frequency                              */
	    f3cont; /* 14; f3 fixed contribution                     */

	signed char rank, /* 16; which side of a boundary wins             */
	    propf1f2,     /* 17; proportion of f1/f2 steady state added at
	                   *     the boundary: 0 none, 1 half, 2 whole     */
	    propf3,       /* 18; same for f3                               */
	    f_ext_trans,  /* 19; external transition time of f1, f2, f3    */
	    f_int_trans,  /* 20; internal transition time of f1, f2, f3    */
	    amp1,         /* 21; amplitude of f1                           */
	    a1cont,       /* 22; contribution to a1 at the boundary        */
	    amp2,         /* 23; amplitude of f2                           */
	    a2cont,       /* 24; contribution to a2                        */
	    amp3,         /* 25; amplitude of f3                           */
	    a3cont,       /* 26; contribution to a3                        */
	    amph,         /* 27; amplitude of hiss                         */
	    ahcont,       /* 28; contribution to ah                        */
	    propa,        /* 29; proportion of ah steady state added       */
	    a_ext_trans,  /* 30; external transition time of the amplitudes */
	    a_int_trans,  /* 31; internal transition time of the amplitudes */
	    attr,         /* 32; attribute bits, see phonemes.h            */
	    hf_pitch;     /* 33; hiss pitch value                          */
} PHONEME;

/*
 * One replay frame - SPCHBUFF in the assembler.  Exactly 9 bytes, and it is
 * this record that both the hardware replay and the STSPEECH.EXE renderer
 * consume.  A frame with a zero pitch period ends the list.
 *
 * The three channels drive wavetable oscillators on real hardware; the
 * renderer treats each Step as a frequency and each WaveIdx as an amplitude.
 */
typedef struct
{
	unsigned __int8 PitchPeriod; /* 0; frame duration / glottal period */
	unsigned __int8 HissLevel;   /* 1; noise channel level, 0-15       */
	unsigned __int8 HissFreq;    /* 2; noise channel period            */
	unsigned __int8 AStep;       /* 3; channel A frequency             */
	unsigned __int8 AWaveIdx;    /* 4; channel A amplitude / wave bank */
	unsigned __int8 BStep;       /* 5; channel B                       */
	unsigned __int8 BWaveIdx;    /* 6                                  */
	unsigned __int8 CStep;       /* 7; channel C                       */
	unsigned __int8 CWaveIdx;    /* 8                                  */
} SpeakBuff;

/*
 * Scratch state for the list builder - varbase / A6 in the assembler.  The
 * "copy" fields hold the value at the start of the current interpolation and
 * the plain fields hold the target.  Offsets are load bearing: the assembler
 * addresses copylength and copylengthb as bytes at offsets 24 and 26.
 */
typedef struct
{
	__int16 copyf1,      /* 0  */
	    f1;              /* 2  */
	__int8 copyamp1,     /* 4  */
	    amp1;            /* 5  */
	__int16 copyf2,      /* 6  */
	    f2;              /* 8  */
	__int8 copyamp2,     /* 10 */
	    amp2;            /* 11 */
	__int16 copyf3,      /* 12 */
	    f3;              /* 14 */
	__int8 copyamp3,     /* 16 */
	    amp3;            /* 17 */
	__int8 copyamphiss;  /* 18 */
	__int8 amphiss;      /* 19 */
	__int8 lengtha;      /* 20; frames left in the frequency transition */
	__int8 lengthb;      /* 21; frames left in the amplitude transition */
	__int8 f_int_trans;  /* 22 */
	__int8 a_int_trans;  /* 23 */
	__int16 copylength;  /* 24; frames of frequency written so far      */
	__int16 copylengthb; /* 26; frames of amplitude written so far      */
} GLOBALSVARS;

#endif /* ST_TYPES_H */
