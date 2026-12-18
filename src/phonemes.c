/*
 * phonemes.c - phoneme text -> phoneme list, and the passes over that list.
 *
 * A transcription of the front end of the original Atari ST program; the
 * assembler is in original/ (STSPEECH.s for the Ghidra listing,
 * STSPEECH_earx.s for the L00xx labels) and the routine each function came
 * from is named in its comment.
 *
 * Some background on why the length rules look the way they do:
 *
 *  - Long vowels and diphthongs are much shorter in a syllable closed by
 *    p, t, k, tSH, f, TH, s or SH.  IY in "beat" is about half the length of
 *    IY in "bead" or "bee", and EY in "place" is much shorter than in
 *    "plays".  Vowel duration is a real cue to meaning here.
 *  - AE, although a short vowel, is generally lengthened before b, d, g, DZ,
 *    m and n, so "bag" is noticeably longer than "back".
 *  - ER and @ are rarely in opposition and do not differ in quality nearly
 *    as much as, say, IY and IH.
 *  - The short vowels IH, AE, AA and UH differ noticeably in quality from
 *    the long vowels they are traditionally paired with.
 */

#include "phonemes.h"

#include <string.h>

/* The list holds indices into Phoneme[] at this stage; BuildListSt later
 * rewrites them as byte offsets. */
#define GETPH(s) (Phoneme + (s))

PPL *Maxppl;

/*
 * phonemes.def is included twice: once to number the phonemes, once to build
 * the table itself.  Everything downstream depends on the two staying in
 * step, which is why they come from the same file.
 */
#define PH(l, p, s, n, f1, f1c, f2, f2c, f3, f3c, r, p12, p3, xt, it, a1, a1c, \
           a2, a2c, a3, a3c, ah, ahc, pa, xta, ita, attr, hp)                  \
	l,
enum
{
#include "phonemes.def"
};
#undef PH

#define PH(l, p, s, n, f1, f1c, f2, f2c, f3, f3c, r, p12, p3, xt, it, a1, a1c, \
           a2, a2c, a3, a3c, ah, ahc, pa, xta, ita, attr, hp)                  \
	{p,  s,   n,  f1,  f1c, f2,  f2c, f3,  f3c, r,   p12, p3,   xt, it,        \
	 a1, a1c, a2, a2c, a3,  a3c, ah,  ahc, pa,  xta, ita, attr, hp},

PHONEME Phoneme[] = {
#include "phonemes.def"
};

/*
 * The table is ordered so that these ranges can be tested with a single
 * comparison, which is exactly what the assembler does.
 */
#define max_yx_dipth pho_oy
#define max_dipthong pho_uw
#define max_vowel    pho_eh
#define max_cons     pho_s
#define max_punc     pho_space

/*
 * The ST stores $FFFF immediately in front of BUFFER, so the entry before
 * the first one always reads back as -1.
 */
#define PREV_PH(buf, p) ((p) == (buf) ? (short)-1 : (p)[-1].ph)

/* ------------------------------------------------------------------ */

/*
 * L0049: phoneme text -> list entries.
 *
 * Blanks are NOT stripped.  A leading space becomes a zero length pho_space
 * entry, and that entry is what seeds the opening transition - drop it and
 * the first phoneme starts abruptly.
 *
 * Returns 0 on success.  A character with no phoneme, or a full buffer,
 * makes the ST abandon the whole line.
 */
int convert(char *in, PPL *buffer)
{
	char c, c1, cmp;
	short p, match2;
	PPL *ppl;
	PHONEME *ph;

	ppl = buffer;
	*(long *)(buffer) = -1l;

	/* The ST keeps a permanent $FFFFFFFF just past BUFFER; nothing ever
	 * writes there, so the list stays terminated however full it gets. */
	Maxppl = buffer + (PPL_MAX - 1);
	*(long *)(buffer + PPL_MAX) = -1l;

	while ((c = *in++) != 0)
	{
		/* Stress and speed markers attach to the phoneme just emitted. */
		if ((c >= '1') && (c <= '9'))
		{
			if (ppl <= buffer)
				return -1;
			if (ppl[-1].rate != 0)
				return -1;
			ppl[-1].rate = c - '0';
			continue;
		}
		if (c == '>')
		{
			if (ppl <= buffer)
				return -1;
			if (ppl[-1].rate != 0)
				return -2;
			ppl[-1].rate = 0x40;
			continue;
		}
		if (c == '<')
		{
			if (ppl <= buffer)
				return -1;
			if (ppl[-1].rate != 0)
				return -3;
			ppl[-1].rate = 0x80;
			continue;
		}

		if ((c >= 'a') && (c <= 'z'))
			c -= 32;
		c1 = *in;
		if ((c1 >= 'a') && (c1 <= 'z'))
			c1 -= 32;

		for (p = 0, ph = Phoneme; p < pho_end; ph++, p++)
		{
			if (ph->pho[0] != c)
				continue;

			/*
			 * A blank in pho[1] means a single character phoneme.  That is
			 * tested before the pair match so a following space is left
			 * alone rather than being swallowed as the second character.
			 */
			cmp = ph->pho[1];
			match2 = (cmp != ' ') && (cmp == c1);

			if (match2 || (cmp == ' '))
			{
				ppl->ph = p;
				ppl->length = 0;
				ppl++->rate = 0;
				if (match2)
					in++;
				break;
			}
		}

		if (p >= pho_end)
			return -1; /* no phoneme for this character */

		/* BUFFER full.  The ST abandons the line here just as it does for
		 * a bad character; the distinct code only lets stspeech_api.c tell
		 * "too long, cut it" from "unspeakable".  speech.c tests != 0. */
		if (ppl >= buffer + PPL_MAX)
			return CONVERT_FULL;
	}

	/* Every utterance ends with a Q, then the terminator. */
	ppl->ph = pho_q;
	ppl->length = 0;
	ppl++->rate = 0;
	*(long *)(ppl++) = -1l;
	*(long *)(ppl) = -1l;

	return 0;
}

/*
 * L0054: make room at ppl and drop the new entry in.
 *
 * The ST always shifts down from the very last slot of BUFFER, so whatever
 * falls off the end is simply lost and the sentinel behind the buffer is
 * never disturbed.
 */
void insert(PPL *ppl, short ph, char rate, char length)
{
	PPL *pcp;

	for (pcp = Maxppl; pcp > ppl; pcp--)
		pcp[0] = pcp[-1];

	ppl->ph = ph;
	ppl->length = length;
	ppl->rate = rate;
}

/*
 * L0057: context sensitive substitutions.
 *
 * Expands the dual phonemes, adds the glide after a diphthong, turns L and R
 * into their dark variants between a vowel and a non-vowel, and voices the
 * consonants around an S.
 */
void dotrans(PPL *buffer)
{
	PPL *ppl;
	PHDUAL *pd;
	short p, q, pre;

	ppl = buffer;

	/* The ST shifts entries around inside its 256 entry BUFFER and drops
	 * whatever falls off the end. */
	Maxppl = ppl + (PPL_MAX - 1);

	while ((p = ppl->ph) >= 0)
	{
		if (p == pho_space)
			if ((p = (++ppl)->ph) < 0)
				return;

		/* Past max_punc the entry is a dual phoneme - "UM" and friends. */
		if (p > max_punc)
		{
			pd = (PHDUAL *)GETPH(p);
			ppl->ph = p = pd->p1;
			insert(ppl + 1, pd->p2, ppl->rate, 0);
			p = ppl->ph;
		}

		/* Diphthongs are followed by a glide, YX or WX depending on where
		 * the diphthong ends up. */
		if (p <= max_dipthong)
		{
			q = pho_yx;
			if (p > max_yx_dipth)
				q = pho_wx;
			insert(ppl + 1, q, ppl->rate, 0);
			p = ppl->ph;
		}

		switch (p)
		{
			case pho_r:
				/* Dark R only after a vowel and before a non-vowel. */
				pre = PREV_PH(buffer, ppl);
				q = ppl[1].ph;
				if ((pre >= 0) && (pre <= max_vowel) &&
				    ((q < 0) || (q > max_vowel)))
					ppl->ph = pho_rx;
				break;

			case pho_l:
				pre = PREV_PH(buffer, ppl);
				q = ppl[1].ph;
				if ((pre >= 0) && (pre <= max_vowel) &&
				    ((q < 0) || (q > max_vowel)))
					ppl->ph = pho_lx;
				break;

			case pho_s:
				if (PREV_PH(buffer, ppl) == pho_g)
				{
					ppl->ph = pho_z;
				}
				else if (ppl[2].ph <= max_vowel)
				{
					/* "spin", "stop", "skin" - the stop voices. */
					if (ppl[1].ph == pho_p)
						ppl[1].ph = pho_b;
					else if (ppl[1].ph == pho_t)
						ppl[1].ph = pho_d;
					else if (ppl[1].ph == pho_k)
						ppl[1].ph = pho_g;
				}
				break;
		}

		ppl++;
	}
}

/*
 * L0065: a stress marker on a vowel is carried back onto the consonant in
 * front of it, so the pitch move starts before the vowel does.
 */
void setpitch(PPL *buffer)
{
	PPL *ppl, *pnext;
	short p, q;
	char r;

	ppl = buffer;
	while ((p = ppl->ph) >= 0)
	{
		pnext = ppl + 1;

		if ((p > max_vowel) && (p < max_cons) && ((q = pnext->ph) >= 0) &&
		    (q <= max_vowel) && ((r = pnext->rate) != 0))
			ppl->rate = r;

		ppl = pnext;
	}
}

/*
 * L0069: a phoneme flagged JOINED is only the first half of the sound, so
 * insert the entry that follows it in the table.
 */
void add_extra(PPL *buffer)
{
	PPL *ppl;
	PHONEME *ph;
	short p;
	char r;

	ppl = buffer;
	while ((p = ppl->ph) >= 0)
	{
		ph = GETPH(p);
		r = ppl++->rate;

		if (ph->attr & JOINED)
			insert(ppl, p + 1, r, 0);
	}
}

/*
 * L006D: give every entry its duration.  Bit 7 of rate lengthens, bit 6
 * shortens, any other non-zero value selects the stressed length.
 */
void setlength(PPL *buffer)
{
	PPL *ppl;
	PHONEME *ph;
	short p, l;
	char r;

	ppl = buffer;
	while ((p = ppl->ph) >= 0)
	{
		ph = GETPH(p);
		l = ph->norm_len;
		r = ppl->rate;

		if (r & 0x80)
			l += 1 + (l >> 1);
		else if (r & 0x40)
			l = 1 + (l >> 1);
		else if (r)
			l = ph->stress_len;

		/* The ST ends this with MOVE.B D1,3(A0) - the store is a byte, so
		 * the narrowing is deliberate. */
		ppl->rate = r & 0x3F;
		ppl++->length = (char)l;
	}
}

/*
 * L0073: stretch the run of consonants leading into a punctuation mark by
 * half again, skipping the unvoiced fricatives.
 */
void tweaklength(PPL *buffer)
{
	PPL *ppl;
	PHONEME *ph;
	int ip;
	short p;

	ppl = buffer;

	while ((p = ppl->ph) >= 0)
	{
		if (p > max_cons)
		{
			/* Scan back over the consonants in front of the mark. */
			for (ip = -1;; ip--)
			{
				p = (ppl + ip < buffer) ? (short)-1 : ppl[ip].ph;

				if (p < 0)
					goto next; /* nothing in front to stretch */
				if (p > max_cons)
					break;
				if (p <= max_vowel)
					break;
			}

			/* Everything from just past the stopping point up to the mark. */
			while (++ip < 0)
			{
				p = ppl[ip].ph;
				ph = GETPH(p);

				if (((ph->attr & FRICATIVE) == 0) || (ph->attr & VOICED))
					ppl[ip].length += 1 + (ppl[ip].length >> 1);
			}
		}
	next:
		ppl++;
	}
}
