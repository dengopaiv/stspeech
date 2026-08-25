/*
 * textrules.c - English text -> phoneme text, by rule.
 *
 * For each character in turn, the rules bucketed under that letter are tried
 * in order; the first whose text, left context and right context all match
 * wins, its phoneme string is emitted and the cursor steps past the letters
 * it consumed.  A character with no matching rule is skipped.
 *
 * The wildcard checks are transcribed from the ST (L0020 for the backwards
 * ones, L002D for the forwards ones), and the exactness of `endings` matters:
 * the ST accepts only ING, ER, ES, ED, ELY and EFUL, never a bare E.
 */

#include "textrules.h"

#include <string.h>

/*
 * Character classes, indexed by character.  Only the printable range is
 * populated; everything else is zero and therefore "not a letter".
 */
const char Typetab[256] = {
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,       /* 0-31 insignificant */
    specbit, /* <space> */
    specbit,
    specbit,
    specbit,
    specbit, /* !"#$ */
    specbit,
    specbit,
    specbit,
    0, /* %&'(  */
    0,
    specbit,
    specbit,
    specbit, /* )*+,  */
    specbit,
    specbit,
    specbit, /* -./   */
    digbit,
    digbit,
    digbit,
    digbit, /* 0123 */
    digbit,
    digbit,
    digbit,
    digbit, /* 4567 */
    digbit,
    digbit,
    specbit,
    specbit, /* 89:; */
    specbit,
    specbit,
    specbit,
    specbit,                                      /* <=>? */
    specbit,                                      /* @ */
    alphabit + vowbit,                            /* A */
    alphabit + conbit + bdgbit,                   /* B */
    alphabit + conbit + cgjbit,                   /* C */
    alphabit + conbit + bdgbit + djlbit,          /* D */
    alphabit + vowbit,                            /* E */
    alphabit + conbit,                            /* F */
    alphabit + conbit + bdgbit + cgjbit,          /* G */
    alphabit + conbit,                            /* H */
    alphabit + vowbit,                            /* I */
    alphabit + conbit + bdgbit + cgjbit + djlbit, /* J */
    alphabit + conbit,                            /* K */
    alphabit + conbit + djlbit,                   /* L */
    alphabit + conbit + bdgbit,                   /* M */
    alphabit + conbit + bdgbit + djlbit,          /* N */
    alphabit + vowbit,                            /* O */
    alphabit + conbit,                            /* P */
    alphabit + conbit,                            /* Q */
    alphabit + conbit + bdgbit + djlbit,          /* R */
    alphabit + conbit + cgjbit + djlbit,          /* S */
    alphabit + conbit + djlbit,                   /* T */
    alphabit + vowbit,                            /* U */
    alphabit + conbit + bdgbit,                   /* V */
    alphabit + conbit + bdgbit,                   /* W */
    alphabit + conbit + cgjbit,                   /* X */
    alphabit + vowbit,                            /* Y */
    alphabit + conbit + cgjbit + bdgbit + djlbit, /* Z */
    0,                                            /* [ */
    0,                                            /* \ */
/*
 * The ST marks ']' as punctuation.  Stefan cleared it to dodge a crash, and
 * the 68000 image inside STSPEECH.EXE is patched the same way - but the crash
 * was really ShapePitchBeforeMark walking off the front of the phoneme list,
 * which is fixed, so the ST's value is restored for the default build.
 */
#ifdef ST_MATCH_WIN32_BUILD
    0, /* ] */
#else
    specbit, /* ] */
#endif
    0, /* ^ */
    0, /* _ */
    0, /* ` */
};

/*
 * textrules.def is included twice: once to build the rule table, once to
 * number the rules so Hashtable can name the first rule of each bucket.
 */
#define RL(m, t, l, r, p) {t, l, r, p},
RULE Rule[] = {
#include "textrules.def"
    {0, 0, 0, 0}};
#undef RL

#define RL(m, t, l, r, p) rule_##m,
enum
{
#include "textrules.def"
	rule_end
};

/* First rule for each starting letter; index 0 is the punctuation bucket. */
int Hashtable[28] = {rule__00, rule_A00, rule_B00, rule_C00, rule_D00, rule_E00,
                     rule_F00, rule_G00, rule_H00, rule_I00, rule_J00, rule_K00,
                     rule_L00, rule_M00, rule_N00, rule_O00, rule_P00, rule_Q00,
                     rule_R00, rule_S00, rule_T00, rule_U00, rule_V00, rule_W00,
                     rule_X00, rule_Y00, rule_Z00, rule_end};

static int convword(char *word, char *pho);
static int pchkspec(char *word, char wild);
static int schkspec(char *word, char wild);

/* ------------------------------------------------------------------ */

/*
 * Converts a whole line in one pass.
 *
 * Blanks are left in for the rules to deal with, so the spacing of the input
 * carries through to the phonemes one for one.  Converting word by word and
 * re-joining would add blanks the ST never emits.
 */
int convstring(char *string, char *pho)
{
	char buf[CONVSTRING_LEAD + CONVSTRING_MAX + 2];
	char *cp, *end, *psave;
	char c;
	int flag;

	psave = pho;

	/*
	 * A left context is matched backwards, and at the start of the line it
	 * can reach past the text.  The ST has its own memory sitting there; here
	 * the run of blanks in front stands in for it, so the walk always lands
	 * on a word boundary rather than on whatever the stack happened to hold.
	 */
	memset(buf, ' ', CONVSTRING_LEAD);
	cp = buf + CONVSTRING_LEAD;
	end = cp + CONVSTRING_MAX;

	while ((cp < end) && (c = *string++) != 0)
	{
		if (c > 'z')
			continue;
		if (c >= 'a')
			c -= 32;

		flag = Typetab[(unsigned char)c];

		if (flag & (alphabit | specbit | digbit))
			*cp++ = c;
	}
	*cp = 0;

	pho += convword(buf + CONVSTRING_LEAD, pho);

	*pho = 0;
	return (int)(pho - psave);
}

/*
 * Converts the letters starting at `word` until the terminator, appending
 * phonemes to `pho`.
 */
static int convword(char *word, char *pho)
{
	int match, sl, nr;
	char *rcmp, *wcmp, *psave;
	char c;
	RULE *r;

	psave = pho;

	while ((c = *word) != 0)
	{
		/* Punctuation and digits all share bucket 0. */
		if ((Typetab[(unsigned char)c] & alphabit) == 0)
			match = 0;
		else
			match = c - '@';

		if ((match < 0) || (match > 26))
			match = 0;

		r = Rule + (nr = Hashtable[match++]);
		nr = Hashtable[match] - nr; /* rules in this bucket */

		do
		{
			match = 0;

			if (0 != strncmp(r->text, word, sl = (int)strlen(r->text)))
				continue;

			/* Left context, matched backwards from just before the word. */
			rcmp = r->left;
			wcmp = word - 1;
			match = 1;
			while ((c = *rcmp++) != 0)
			{
				if (c > 9)
					match = (*wcmp == c) ? 1 : 0;
				else
					match = pchkspec(wcmp, c);

				if (match == 0)
					break;

				/* conseq can match zero characters and still succeed, hence
				 * the mask - it returns a large value with a zero low byte. */
				wcmp -= (match & 0x0FF);
			}
			if (match == 0)
				continue;

			/* Right context, from just past the matched letters. */
			wcmp = word + sl;
			rcmp = r->right;
			while ((c = *rcmp++) != 0)
			{
				if (c > 9)
					match = (*wcmp == c) ? 1 : 0;
				else
					match = schkspec(wcmp, c);

				if (match == 0)
					break;

				wcmp += (match & 0x0FF);
			}
			if (match == 0)
				continue;

			rcmp = r->pho;
			while (*rcmp)
				*pho++ = *rcmp++;

			word += sl; /* eat the letters this rule consumed */
			break;
		} while ((--nr > 0) && (*r++->text != 0));

		/* Nothing matched - skip the character. */
		if (match == 0)
			word++;
	}

	*pho = 0;
	return (int)(pho - psave);
}

/* ------------------------------------------------------------------ */
/* Wildcards                                                           */
/* ------------------------------------------------------------------ */

/* L0020: matches backwards; `word` points at the character to test. */
static int pchkspec(char *word, char wild)
{
	int flag;
	char c;

	flag = Typetab[(unsigned char)(c = *word--)];

	switch (wild)
	{
		case notalpha:
			return ((flag & alphabit) ? 0 : 1);
		case vowel:
			return ((flag & vowbit) ? 1 : 0);
		case consonant:
			return ((flag & conbit) ? 1 : 0);
		case bdg:
			return ((flag & bdgbit) ? 1 : 0);

		case cgj:
			if (flag & cgjbit)
				return 1;
			if (c != 'H')
				return 0;
			return (((*word == 'C') || (*word == 'S')) ? 2 : 0);

		case djl:
			if (flag & djlbit)
				return 1;
			if (c != 'H')
				return 0;
			return (((*word == 'C') || (*word == 'S') || (*word == 'T')) ? 2
			                                                             : 0);

		case eiy:
			return (((c == 'E') || (c == 'I') || (c == 'Y')) ? 1 : 0);

		case conseq:
			/* Succeeds without advancing when there is no consonant. */
			if ((flag & conbit) == 0)
				return 0x1000;
			flag = 1;
			while (Typetab[(unsigned char)*word] & conbit)
			{
				word--;
				flag++;
			}
			return flag;

		default:
			return 0;
	}
}

/* L002D: matches forwards; `word` points at the character to test. */
static int schkspec(char *word, char wild)
{
	int flag;
	char c;

	flag = Typetab[(unsigned char)(c = *word++)];

	switch (wild)
	{
		case notalpha:
			return ((flag & alphabit) ? 0 : 1);
		case vowel:
			return ((flag & vowbit) ? 1 : 0);
		case consonant:
			return ((flag & conbit) ? 1 : 0);
		case bdg:
			return ((flag & bdgbit) ? 1 : 0);

		/*
		 * The ST tests the class bit first and only then the H digraph, so
		 * for "CH" it reports one character consumed where this reports two.
		 * That difference is invisible: no rule in textrules.def has Cgj or
		 * Djl anywhere but last in a right context, so the count is never
		 * used.  Worth knowing if you ever add one that does.
		 */
		case cgj:
			if ((*word == 'H') && ((c == 'C') || (c == 'S')))
				return 2;
			return ((flag & cgjbit) ? 1 : 0);

		case djl:
			if ((*word == 'H') && (c == 'C' || c == 'S' || c == 'T'))
				return 2;
			return ((flag & djlbit) ? 1 : 0);

		case eiy:
			return (((c == 'E') || (c == 'I') || (c == 'Y')) ? 1 : 0);

		case conseq:
			if ((flag & conbit) == 0)
				return 0x1000;
			flag = 1;
			while (Typetab[(unsigned char)*word] & conbit)
			{
				word++;
				flag++;
			}
			return flag;

		case endings:
			/*
			 * Only these six count.  A bare E is NOT an ending - letting one
			 * through turns "eve" into IY2V and "seven" into SIY2VEHN.
			 */
			if (0 == strncmp(word - 1, "ING", 3))
				return 3;
			if (c != 'E')
				return 0;
			if (0 == strncmp(word, "LY", 2))
				return 3;
			if (0 == strncmp(word, "FUL", 3))
				return 4;
			c = *word;
			if (c == 'R' || c == 'S' || c == 'D')
				return 2;
			return 0;

		default:
			return 0;
	}
}
