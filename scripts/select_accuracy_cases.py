"""Developer-only: regenerate tests/accuracy_cases.json from the pinned FLEURS TSV.

The selection rule is fixed here, before any recognition result is seen:
one clip per sentence, no digits in the reference (spoken-number formatting is
ambiguous and is scored separately later), 50 female and 50 male readers,
ordered by a salted SHA-256 of the clip name. With --numbers, it instead takes
every sentence whose numbers are all clean written forms (see number_forms.py),
one clip each. With --passages, it joins the main 100 clips, in their existing
order, into passages of five sentences read by one gender: longer audio in which
a whole sentence can go missing. FLEURS has no speaker IDs, so
distinct readers are likely but not guaranteed. Never edit the output by hand
or reselect after inspecting results; change SALT only with a new baseline.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re

from number_forms import eligible, references_and_checks

SALT = 'mika-accuracy-v1:'
PER_GENDER = 50
PASSAGE_SENTENCES = 5
SOURCE = {
    'dataset': 'google/fleurs en_us test (CC BY 4.0)',
    'revision': '70bb2e84b976b7e960aa89f1c648e09c59f894dd',
    'tsv_sha256': '74c046239374deeb60fa63f258f907388093a32bcaa3140965f70ef05c79f7ca',
}
# Negations whose loss would invert meaning. Contractions also accept expansions.
NEGATIONS = {'not', 'no', 'never', 'cannot', 'nor', 'without', 'nothing', 'none', 'nobody', 'neither'}
CONTRACTIONS = {"can't": ['cannot', 'can not'], "won't": ['will not'], "shan't": ['shall not']}


def expand_contractions(reference):
    def expand(match):
        word = match.group(0)
        folded = word.casefold().replace('\u2019', "'")
        return CONTRACTIONS.get(folded, [folded[:-3] + ' not'])[0]
    return re.sub(r"\b[A-Za-z]+n['\u2019]t\b", expand, reference)


def negation_checks(reference):
    checks, seen = [], set()
    for word in re.findall(r"[a-z]+(?:'[a-z]+)?", reference.casefold().replace('’', "'")):
        if word in seen:
            continue
        if word in NEGATIONS:
            checks.append({'label': 'negation: ' + word, 'expected': word})
        elif word.endswith("n't"):
            expansions = CONTRACTIONS.get(word, [word[:-3] + ' not'])
            checks.append({'label': 'negation: ' + word, 'expected': word, 'acceptable': expansions[:1]})
        else:
            continue
        seen.add(word)
    return checks


def select(rows):
    by_sentence = {}
    for row in rows:
        sentence_id, name, reference, gender = row[0], row[1], row[2], row[-1]
        if re.search(r'\d', reference) or gender not in ('FEMALE', 'MALE'):
            continue
        rank = hashlib.sha256((SALT + name).encode()).hexdigest()
        best = by_sentence.get(sentence_id)
        if best is None or rank < best[0]:
            by_sentence[sentence_id] = (rank, name, reference, gender, sentence_id)
    chosen = []
    for gender in ('FEMALE', 'MALE'):
        pool = sorted(value for value in by_sentence.values() if value[3] == gender)
        if len(pool) < PER_GENDER:
            raise ValueError(f'Only {len(pool)} eligible {gender} clips')
        chosen.extend(pool[:PER_GENDER])
    chosen.sort()
    cases = []
    for _, name, reference, gender, sentence_id in chosen:
        case = {'id': f'fleurs-{sentence_id}-{gender[0].lower()}', 'audio': 'audio/' + name,
                'reference': reference, 'critical_checks': negation_checks(reference)}
        expanded = expand_contractions(reference)
        if expanded != reference:
            # "do not" is as correct as "don't"; score against whichever matches.
            case['acceptable_references'] = [expanded]
        cases.append(case)
    return cases


def select_numbers(rows):
    """Every sentence whose numbers are all clean written forms, one clip each."""
    by_sentence = {}
    for row in rows:
        sentence_id, name, reference, gender = row[0], row[1], row[2], row[-1]
        if not eligible(reference):
            continue
        rank = hashlib.sha256((SALT + name).encode()).hexdigest()
        if sentence_id not in by_sentence or rank < by_sentence[sentence_id][0]:
            by_sentence[sentence_id] = (rank, name, reference, gender, sentence_id)
    cases = []
    for _, name, reference, gender, sentence_id in sorted(by_sentence.values()):
        variants, checks = references_and_checks(reference)
        case = {'id': f'fleurs-num-{sentence_id}-{gender[0].lower()}', 'audio': 'audio/' + name,
                'reference': reference, 'critical_checks': checks + negation_checks(reference)}
        alternatives = [variant for variant in variants[1:]]
        expanded = expand_contractions(reference)
        if expanded != reference:
            alternatives.append(expanded)
        if alternatives:
            case['acceptable_references'] = alternatives
        cases.append(case)
    return cases


def passages(cases):
    """Join the main clips, in their fixed order, into five-sentence passages."""
    joined = []
    for gender in ('f', 'm'):
        pool = [case for case in cases if case['id'].endswith('-' + gender)]
        for start in range(0, len(pool), PASSAGE_SENTENCES):
            group = pool[start:start + PASSAGE_SENTENCES]
            name = f'fleurs-passage-{start // PASSAGE_SENTENCES + 1:02}-{gender}'
            sentences = [case['reference'] for case in group]
            reference = ' '.join(sentences)
            passage = {'id': name, 'audio': f'audio/{name}.wav',
                       'clips': [Path(case['audio']).name for case in group],
                       'sentences': sentences, 'reference': reference,
                       'critical_checks': negation_checks(reference)}
            expanded = expand_contractions(reference)
            if expanded != reference:
                passage['acceptable_references'] = [expanded]
            joined.append(passage)
    return joined


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tsv', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    kind = parser.add_mutually_exclusive_group()
    kind.add_argument('--numbers', action='store_true',
                      help='select the sentences with written numbers instead')
    kind.add_argument('--passages', action='store_true',
                      help='join the main clips into five-sentence passages instead')
    args = parser.parse_args()
    if hashlib.sha256(args.tsv.read_bytes()).hexdigest() != SOURCE['tsv_sha256']:
        raise SystemExit('TSV does not match the pinned FLEURS revision')
    with args.tsv.open(encoding='utf-8', newline='') as source:
        rows = list(csv.reader(source, delimiter='\t', quoting=csv.QUOTE_NONE))
    cases = select_numbers(rows) if args.numbers else select(rows)
    if args.passages:
        cases = passages(cases)
    manifest = {'schema_version': 1,
                'scope': 'Public read speech for regression tracking, not natural dictation accuracy. '
                         'Selected by scripts/select_accuracy_cases.py; never reselect after seeing results.',
                'source': SOURCE, 'cases': cases}
    args.output.write_text(json.dumps(manifest, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
    checks = [check['label'].split(':')[0] for case in manifest['cases'] for check in case['critical_checks']]
    print(len(manifest['cases']), 'cases,', checks.count('number'), 'number checks,',
          checks.count('negation'), 'negation checks')


if __name__ == '__main__':
    main()
