"""Optional number expansion for the NVDA add-on.

The 1986 rules read numbers one digit at a time - "1986" is "one nine eight
six" - with a handful of exceptions written into textrules.def ("1st", "2nd",
"520ST", "1040ST" and so on).  That is how the ST sounds.  For everyday
reading "one thousand nine hundred and eighty six" is more use, so the add-on
does this unless it is switched off.

The native GUI offers the same thing, off by default, from
src/stspeech_numbers.c.  The two have to agree: tools/test_api.py compares
them, so a change to one is a change to both.

Only free-standing numbers are touched.  A number joined to letters is left
for the rules, so "520ST", "1st" and "10th" still reach the exceptions that
were written for them.

Written for this repository in 2026 by dengopaiv; MIT, as LICENSE.
"""

import re

_ONES = ("zero one two three four five six seven eight nine ten eleven twelve "
         "thirteen fourteen fifteen sixteen seventeen eighteen nineteen").split()
_TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()
_SCALES = ["", "thousand", "million", "billion", "trillion", "quadrillion"]

# Digits not touching a letter or another digit.  Thousands separators and
# one decimal part are taken in as part of the number; a leading minus only
# where it cannot be a hyphen between words.
_NUMBER = re.compile(
    r"(?<![A-Za-z0-9.,])"
    r"(?P<sign>-(?=\d))?"
    r"(?P<int>\d{1,3}(?:,\d{3})+|\d+)"
    r"(?:\.(?P<frac>\d+))?"
    r"(?![A-Za-z0-9]|[.,]\d)")


def _below_thousand(n):
    words = []
    if n >= 100:
        words += [_ONES[n // 100], "hundred"]
        n %= 100
        if n:
            words.append("and")  # British, as the program's authors were
    if n >= 20:
        words.append(_TENS[n // 10])
        if n % 10:
            words.append(_ONES[n % 10])
    elif n or not words:
        words.append(_ONES[n])
    return words


def integer_words(n):
    """1986 -> 'one thousand nine hundred and eighty six'."""
    if n == 0:
        return "zero"
    groups = []
    while n:
        groups.append(n % 1000)
        n //= 1000
    if len(groups) > len(_SCALES):
        return None  # too long to be read as a number; leave it as digits
    words = []
    for i in range(len(groups) - 1, -1, -1):
        g = groups[i]
        if not g:
            continue
        part = _below_thousand(g)
        # "one thousand and five": the "and" belongs before a last group
        # under a hundred, as it does inside one.
        if i == 0 and len(groups) > 1 and g < 100:
            part = ["and"] + part
        words += part
        if _SCALES[i]:
            words.append(_SCALES[i])
    return " ".join(words)


def _replace(m):
    digits = m.group("int").replace(",", "")
    if len(digits) > 1 and digits.startswith("0"):
        return m.group(0)  # a code such as 007, not a quantity
    words = integer_words(int(digits))
    if words is None:
        return m.group(0)
    if m.group("sign"):
        words = "minus " + words
    if m.group("frac"):
        words += " point " + " ".join(_ONES[int(d)] for d in m.group("frac"))
    # No blanks added around it: the match never touches a letter or a digit,
    # and a blank before a full stop would turn it into "point" (rule _17).
    return words


def expand_numbers(text):
    """Free-standing numbers in `text` written out as English words."""
    return _NUMBER.sub(_replace, text)
