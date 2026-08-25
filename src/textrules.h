/*
 * textrules.h - English text -> phoneme text, by rule.
 *
 * Each rule matches a run of letters in a left and right context, and
 * replaces it with a phoneme string.  The rules live in textrules.def and
 * are bucketed by first letter, so only the rules for the letter under the
 * cursor are ever tried.
 */

#ifndef TEXTRULES_H
#define TEXTRULES_H

/* ------------------------------------------------------------------ */
/* Character classes - one Typetab entry per character                 */
/* ------------------------------------------------------------------ */

#define alphabit 0x001 /* a letter                        */
#define vowbit   0x002 /* a vowel, Y included             */
#define conbit   0x004 /* a consonant                     */
#define cgjbit   0x008 /* c, g, j, s, x or z              */
#define bdgbit   0x010 /* b, d, g, j, m, n, r, v, w or z  */
#define djlbit   0x020 /* d, j, l, n, r, s, t or z        */
#define specbit  0x040 /* punctuation                     */
#define digbit   0x080 /* a digit                         */

/* ------------------------------------------------------------------ */
/* Context wildcards                                                   */
/* ------------------------------------------------------------------ */

/*
 * A context is a string of literal characters and these wildcards.  Left
 * contexts are written backwards, since they are matched away from the
 * cursor.  Values below 10 are wildcards; anything else is a literal.
 */
#define notalpha  0x01 /* any non-letter, e.g. a word boundary   */
#define vowel     0x02
#define consonant 0x03
#define bdg       0x04
#define cgj       0x05 /* also matches the CH / SH digraphs      */
#define djl       0x06 /* also matches CH / SH / TH              */
#define eiy       0x07 /* e, i or y                              */
#define conseq    0x08 /* a run of consecutive consonants        */
#define endings   0x09 /* ING, ER, ES, ED, ELY or EFUL           */

/* The same values spelt as strings, for use in textrules.def. */
#define Notalpha  "\x01"
#define Vowel     "\x02"
#define Consonant "\x03"
#define Bdg       "\x04"
#define Cgj       "\x05"
#define Djl       "\x06"
#define Eiy       "\x07"
#define Conseq    "\x08"
#define Endings   "\x09"

/* ------------------------------------------------------------------ */

typedef struct
{
	char *text;  /* the letters to match at the cursor  */
	char *left;  /* context before it, written backwards */
	char *right; /* context after it                     */
	char *pho;   /* what to emit                         */
} RULE;

/* Longest input line convstring will look at; main reads at most 255. */
#define CONVSTRING_MAX 256

/*
 * Blanks kept in front of the text.  The longest left context in
 * textrules.def reaches 16 characters back, so this covers the worst case.
 */
#define CONVSTRING_LEAD 24

/*
 * Converts a whole line.  Blanks are passed through one for one, so the
 * spacing of the input carries into the phoneme text.  Returns the length
 * written to pho.
 */
int convstring(char *string, char *pho);

#endif /* TEXTRULES_H */
