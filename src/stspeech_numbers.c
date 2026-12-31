/*
 * stspeech_numbers.c - optional number expansion: "1986" -> "one thousand
 * nine hundred and eighty six".
 *
 * The 1986 rules read numbers one digit at a time, with a handful of
 * exceptions written into textrules.def ("1st", "2nd", "520ST", "1040ST").
 * That is how the ST sounds and it stays the default in the GUI; the NVDA
 * add-on turns this on, because for everyday reading a number spoken digit
 * by digit is a defect.  The native GUI offers it as a check box.  It only
 * rewrites the text handed to the engine.
 *
 * Only free-standing numbers are touched.  The rule is, as a regular
 * expression (python/stspeech_numbers.py is the same thing in Python, for the
 * add-on, and tools/test_api.py checks this file against it on fixed and
 * random input):
 *
 *   (?<![A-Za-z0-9.,]) (-(?=\d))? (\d{1,3}(?:,\d{3})+ | \d+) (?:\.(\d+))?
 *   (?![A-Za-z0-9]|[.,]\d)
 *
 * so a number joined to letters is left for the rules, and so is anything
 * that looks like a version, a code or a time with more than one dot.  The
 * matcher below tries the alternatives in the order a backtracking regex
 * engine would, so that the two agree on every input, not just the
 * sensible ones.
 *
 * Written in 2026 by dengopaiv; MIT, as LICENSE.
 */

#include "stspeech_api.h"

#include <string.h>

static const char *const kOnes[20] = {
    "zero",    "one",     "two",       "three",    "four",
    "five",    "six",     "seven",     "eight",    "nine",
    "ten",     "eleven",  "twelve",    "thirteen", "fourteen",
    "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};

static const char *const kTens[10] = {"",      "",      "twenty", "thirty",
                                      "forty", "fifty", "sixty",  "seventy",
                                      "eighty", "ninety"};

static const char *const kScales[6] = {"",        "thousand", "million",
                                       "billion", "trillion", "quadrillion"};

/* ------------------------------------------------------------------ */
/* Output, snprintf style: count everything, write what fits           */
/* ------------------------------------------------------------------ */

typedef struct
{
	char *out;
	size_t cap;
	size_t len;
} Out;

static void PutN(Out *o, const char *s, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++, o->len++)
		if (o->len + 1 < o->cap)
			o->out[o->len] = s[i];
}

static void Put(Out *o, const char *s)
{
	PutN(o, s, strlen(s));
}

/* Words are joined with single blanks; `first` says whether one is due. */
static void Word(Out *o, int *first, const char *w)
{
	if (!*first)
		Put(o, " ");
	Put(o, w);
	*first = 0;
}

/* ------------------------------------------------------------------ */
/* Saying a number                                                     */
/* ------------------------------------------------------------------ */

static void BelowThousand(Out *o, int *first, int n)
{
	int any = 0;

	if (n >= 100)
	{
		Word(o, first, kOnes[n / 100]);
		Word(o, first, "hundred");
		n %= 100;
		any = 1;
		if (n)
			Word(o, first, "and"); /* British, as the program's authors */
	}
	if (n >= 20)
	{
		Word(o, first, kTens[n / 10]);
		if (n % 10)
			Word(o, first, kOnes[n % 10]);
	}
	else if (n || !any)
	{
		Word(o, first, kOnes[n]);
	}
}

/*
 * The digits d[0..n), no leading zero unless the number is 0.  Returns 0
 * if it is too long to say (more than six groups of three), and then
 * writes nothing.
 */
static int IntegerWords(Out *o, int *first, const char *d, int n)
{
	int groups = (n + 2) / 3;
	int g;

	if (groups > 6)
		return 0;

	if (n == 1 && d[0] == '0')
	{
		Word(o, first, "zero");
		return 1;
	}

	for (g = groups - 1; g >= 0; g--)
	{
		/* Group g covers the digits that are 3g..3g+2 from the right. */
		int hi = n - 3 * g; /* one past its last digit */
		int lo = hi - 3 < 0 ? 0 : hi - 3;
		int v = 0, i;

		for (i = lo; i < hi; i++)
			v = v * 10 + (d[i] - '0');
		if (!v)
			continue;

		/* "one thousand and five": the "and" belongs before a last group
		 * under a hundred, as it does inside one. */
		if (g == 0 && groups > 1 && v < 100)
			Word(o, first, "and");

		BelowThousand(o, first, v);
		if (g)
			Word(o, first, kScales[g]);
	}
	return 1;
}

/* ------------------------------------------------------------------ */
/* Finding a number                                                    */
/* ------------------------------------------------------------------ */

static int IsDigit(char c)
{
	return c >= '0' && c <= '9';
}

static int IsAlnum(char c)
{
	return IsDigit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static int Digits(const char *s, int at)
{
	int n = 0;

	while (IsDigit(s[at + n]))
		n++;
	return n;
}

/* (?![A-Za-z0-9]|[.,]\d) at s[at]. */
static int EndsHere(const char *s, int at)
{
	if (IsAlnum(s[at]))
		return 0;
	if ((s[at] == '.' || s[at] == ',') && IsDigit(s[at + 1]))
		return 0;
	return 1;
}

typedef struct
{
	int intStart, intEnd; /* the integer part, commas included */
	int fracStart, fracEnd; /* the decimals, or both 0             */
	int end;                /* one past the whole match            */
} Match;

/* The optional decimals after an integer ending at `e`, then the end
 * test: the longest decimals first, then fewer, then none. */
static int TryTail(const char *s, int e, Match *m)
{
	if (s[e] == '.' && IsDigit(s[e + 1]))
	{
		int k;

		for (k = Digits(s, e + 1); k >= 1; k--)
			if (EndsHere(s, e + 1 + k))
			{
				m->intEnd = e;
				m->fracStart = e + 1;
				m->fracEnd = e + 1 + k;
				m->end = e + 1 + k;
				return 1;
			}
	}
	if (EndsHere(s, e))
	{
		m->intEnd = e;
		m->fracStart = m->fracEnd = 0;
		m->end = e;
		return 1;
	}
	return 0;
}

/* The integer part from `d`, in the regex's order of preference. */
static int TryInteger(const char *s, int d, Match *m)
{
	int run = Digits(s, d);
	int k, n;

	m->intStart = d;

	/* \d{1,3}(?:,\d{3})+ : the most leading digits first, then the most
	 * groups. */
	for (k = run < 3 ? run : 3; k >= 1; k--)
	{
		int ends[64];
		int groups = 0, e = d + k;

		/* A group needs exactly ",ddd", and the first digit after the
		 * leading ones must be the comma. */
		if (k < run)
			continue;
		while (groups < 64 && s[e] == ',' && Digits(s, e + 1) >= 3)
		{
			e += 4;
			ends[groups++] = e;
		}
		for (n = groups; n >= 1; n--)
			if (TryTail(s, ends[n - 1], m))
				return 1;
	}

	/* \d+ : longest first. */
	for (n = run; n >= 1; n--)
		if (TryTail(s, d + n, m))
			return 1;

	return 0;
}

int st_api_expand_numbers(const char *text, char *out, int cap)
{
	Out o;
	int i = 0;

	o.out = out;
	o.cap = (out && cap > 0) ? (size_t)cap : 0;
	o.len = 0;

	while (text[i])
	{
		char prev = i ? text[i - 1] : 0;
		Match m = {0};
		int found = 0, sign = 0;

		/* (?<![A-Za-z0-9.,]) */
		if (!(i && (IsAlnum(prev) || prev == '.' || prev == ',')))
		{
			if (text[i] == '-' && IsDigit(text[i + 1]))
			{
				sign = 1;
				found = TryInteger(text, i + 1, &m);
			}
			else if (IsDigit(text[i]))
			{
				found = TryInteger(text, i, &m);
			}
		}

		if (!found)
		{
			PutN(&o, text + i, 1);
			i++;
			continue;
		}

		{
			char digits[64];
			int nd = 0, j, first = 1;
			Out save = o;

			for (j = m.intStart; j < m.intEnd && nd < 63; j++)
				if (text[j] != ',')
					digits[nd++] = text[j];

			/* A code such as 007, not a quantity, or a number too long to
			 * say: keep it as written. */
			if (nd > 1 && digits[0] == '0')
				found = 0;
			else
			{
				if (sign)
					Word(&o, &first, "minus");
				found = IntegerWords(&o, &first, digits, nd);
			}

			if (!found)
			{
				o = save;
				PutN(&o, text + i, (size_t)(m.end - i));
				i = m.end;
				continue;
			}

			if (m.fracEnd > m.fracStart)
			{
				Word(&o, &first, "point");
				for (j = m.fracStart; j < m.fracEnd; j++)
					Word(&o, &first, kOnes[text[j] - '0']);
			}

			/* No blanks around it: the match never touches a letter or a
			 * digit, and a blank before a full stop would make it "point"
			 * (rule _17). */
			i = m.end;
		}
	}

	if (o.cap)
		o.out[o.len < o.cap ? o.len : o.cap - 1] = 0;

	return (int)o.len;
}
