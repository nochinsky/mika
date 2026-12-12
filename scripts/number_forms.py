"""Predeclared spoken forms of written English numbers, for accuracy references only.

A number counts as recognized when the transcript contains its written form or
any form generated here. Rules are fixed in code, never extended after looking
at recognition output. Nothing here runs in installed Mika.
"""
import re

ONES = ['zero', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten',
        'eleven', 'twelve', 'thirteen', 'fourteen', 'fifteen', 'sixteen', 'seventeen', 'eighteen', 'nineteen']
TENS = ['', '', 'twenty', 'thirty', 'forty', 'fifty', 'sixty', 'seventy', 'eighty', 'ninety']
SCALES = [(10 ** 9, 'billion'), (10 ** 6, 'million'), (1000, 'thousand'), (100, 'hundred')]
ORDINAL = {'one': 'first', 'two': 'second', 'three': 'third', 'five': 'fifth', 'eight': 'eighth',
           'nine': 'ninth', 'twelve': 'twelfth'}
# A clean written number: integer (optionally comma-grouped), decimal, ordinal or decade.
TOKEN = re.compile(r"'?\d{1,3}(?:,\d{3})+(?:\.\d+)?|'?\d+(?:\.\d+)?(?:st|nd|rd|th|s)?")


def _below_hundred(n, hyphen):
    if n < 20:
        return ONES[n]
    tens, ones = divmod(n, 10)
    return TENS[tens] + (('-' if hyphen else ' ') + ONES[ones] if ones else '')


def cardinal(n, hyphen=False, use_and=False):
    """English cardinal words: 117 -> 'one hundred seventeen'."""
    if n < 100:
        return _below_hundred(n, hyphen)
    for value, name in SCALES:
        if n >= value:
            head, rest = divmod(n, value)
            words = cardinal(head, hyphen, use_and) + ' ' + name
            if rest:
                joiner = ' and ' if use_and and rest < 100 else ' '
                words += joiner + cardinal(rest, hyphen, use_and)
            return words
    raise ValueError(n)


def _ordinal(words):
    last = words.replace('-', ' ').split()[-1]
    if last in ORDINAL:
        ending = ORDINAL[last]
    elif last.endswith('y'):
        ending = last[:-1] + 'ieth'
    else:
        ending = last + 'th'
    return words[:len(words) - len(last)] + ending


def _year(n, hyphen):
    """Year-style readings for 1100-2099: 1980 -> 'nineteen eighty'."""
    forms = []
    if 2000 <= n <= 2009:
        forms.append(cardinal(n, hyphen))
        if n > 2000:
            forms.append('two thousand and ' + ONES[n - 2000])
    if 2010 <= n <= 2099 or 1100 <= n <= 1999:
        high, low = divmod(n, 100)
        if low == 0:
            forms.append(_below_hundred(high, hyphen) + ' hundred')
        elif low < 10:
            forms.append(_below_hundred(high, hyphen) + ' oh ' + ONES[low])
        else:
            forms.append(_below_hundred(high, hyphen) + ' ' + _below_hundred(low, hyphen))
    return forms


def _plural(words):
    return words[:-1] + 'ies' if words.endswith('y') else words + 's'


def spoken_forms(token):
    """Accepted forms of one written number, the written form first."""
    core = token.lstrip("'")
    forms = [token]
    if ',' in core:
        forms.append(core.replace(',', ''))
    for hyphen in (False, True):
        for use_and in (False, True):
            if core.endswith('s') and not core[:-1].isdigit():
                continue
            if core.endswith('s'):  # Decades: 1960s, '90s.
                digits = core[:-1]
                n = int(digits)
                if len(digits) == 4:
                    forms += [_plural(year) for year in _year(n, hyphen)]
                else:
                    forms.append(_plural(_below_hundred(n % 100, hyphen)))
            elif core[-2:] in ('st', 'nd', 'rd', 'th'):
                forms.append(_ordinal(cardinal(int(core[:-2]), hyphen, use_and)))
            elif '.' in core:
                whole, fraction = core.replace(',', '').split('.')
                forms.append(cardinal(int(whole), hyphen, use_and) + ' point ' +
                             ' '.join(ONES[int(digit)] for digit in fraction))
            else:
                n = int(core.replace(',', ''))
                forms.append(cardinal(n, hyphen, use_and))
                if len(core) == 4 and 1100 <= n <= 2099:
                    forms += _year(n, hyphen)
    unique = []
    for form in forms:
        if form not in unique:
            unique.append(form)
    return unique


def eligible(reference):
    """True when every token containing a digit is a clean written number."""
    tokens = [word.strip('.,;:()"!?') for word in reference.split() if re.search(r'\d', word)]
    return bool(tokens) and all(TOKEN.fullmatch(word) for word in tokens)


def references_and_checks(reference):
    """Reference variants and one critical check per distinct number.

    Variant k uses each number's k-th form (or its last), so every accepted form
    appears in some declared reference, as evaluate_spoken.py requires.
    """
    numbers = []
    for match in TOKEN.finditer(reference):
        if match.group(0) not in numbers:
            numbers.append(match.group(0))
    forms = {number: spoken_forms(number) for number in numbers}
    variants = []
    for k in range(max(len(value) for value in forms.values())):
        variant = TOKEN.sub(lambda m: forms[m.group(0)][min(k, len(forms[m.group(0)]) - 1)], reference)
        if variant not in variants:
            variants.append(variant)
    checks = [{'label': 'number: ' + number, 'expected': forms[number][0], 'acceptable': forms[number][1:]}
              for number in numbers]
    return variants, checks
