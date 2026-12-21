"""Compare an evaluate_spoken.py report with the recorded accuracy baseline.

Fails on a clear regression: word error rate (raw or formatted) more than
TOLERANCE above the baseline, a clip newly flagged for a lost negation, more
numbers missed, more whole sentences dropped, or more pipeline/preservation failures. Improvements pass; record them with
--record so later regressions are measured from the better number.
Reads only aggregate numbers and case IDs; reports omit transcripts.
"""
import argparse
import json
from pathlib import Path

TOLERANCE = 0.005  # 0.5 percentage points of word error rate.
MODES = ('raw', 'formatted')


def flags(case, mode, kind):
    return [flag for flag in case.get(mode, {}).get('critical_review_flags', [])
            if flag['label'].startswith(kind + ':')]


def summarize(report):
    flagged = sorted({case['id'] for case in report['cases'] for mode in MODES
                      if flags(case, mode, 'negation')})
    summary = report['summary']
    return {'manifest_sha256': report['manifest_sha256'],
            'cases': summary['cases'],
            'wer': {mode: summary[mode]['wer'] for mode in MODES},
            'negation_flagged_cases': flagged,
            'numbers_missed': {mode: sum(len(flags(case, mode, 'number')) for case in report['cases'])
                               for mode in MODES},
            'sentences_dropped': {mode: sum(len(flags(case, mode, 'sentence')) for case in report['cases'])
                                  for mode in MODES},
            'pipeline_or_preservation_failures': summary['pipeline_or_preservation_failures']}


def regressions(current, baseline):
    problems = []
    if current['manifest_sha256'] != baseline['manifest_sha256'] or current['cases'] != baseline['cases']:
        return ['the accuracy cases changed; record a new baseline with --record']
    for mode in MODES:
        now, before = current['wer'][mode], baseline['wer'][mode]
        if now is None:
            problems.append(f'{mode}: no clip was scored')
        elif now > before + TOLERANCE:
            problems.append(f'{mode} WER {now:.2%} is worse than the baseline {before:.2%} '
                            f'by more than {TOLERANCE:.1%}')
    new_flags = sorted(set(current['negation_flagged_cases']) - set(baseline['negation_flagged_cases']))
    if new_flags:
        problems.append('negation newly lost in: ' + ', '.join(new_flags))
    for key, problem in (('numbers_missed', 'numbers missed'), ('sentences_dropped', 'sentences dropped')):
        for mode in MODES:
            now, before = current[key][mode], baseline.get(key, {}).get(mode, 0)
            if now > before:
                problems.append(f'{mode}: {now} {problem}, up from {before}')
    if current['pipeline_or_preservation_failures'] > baseline['pipeline_or_preservation_failures']:
        problems.append('pipeline or word-preservation failures rose from '
                        f"{baseline['pipeline_or_preservation_failures']} to "
                        f"{current['pipeline_or_preservation_failures']}")
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', required=True, type=Path)
    parser.add_argument('--baseline', required=True, type=Path)
    parser.add_argument('--record', action='store_true', help='write the report as the new baseline')
    args = parser.parse_args()
    current = summarize(json.loads(args.report.read_text(encoding='utf-8')))
    def percent(value):
        return 'n/a' if value is None else f'{value:.2%}'
    print(f"Accuracy on {current['cases']} public clips ({args.report.name}): raw WER {percent(current['wer']['raw'])}, "
          f"formatted WER {percent(current['wer']['formatted'])}, "
          f"negation flags {len(current['negation_flagged_cases'])}, "
          f"numbers missed {current['numbers_missed']['raw']} raw / {current['numbers_missed']['formatted']} formatted, "
          f"sentences dropped {current['sentences_dropped']['raw']} raw / "
          f"{current['sentences_dropped']['formatted']} formatted, "
          f"failures {current['pipeline_or_preservation_failures']}")
    if args.record:
        args.baseline.write_text(json.dumps(current, indent=1) + '\n', encoding='utf-8')
        print('Recorded baseline:', args.baseline)
        return 0
    if not args.baseline.is_file():
        print('No baseline recorded yet; rerun with --record to create', args.baseline)
        return 1
    problems = regressions(current, json.loads(args.baseline.read_text(encoding='utf-8')))
    for problem in problems:
        print('REGRESSION:', problem)
    if not problems:
        print('PASS: no accuracy regression against', args.baseline.name)
    return 1 if problems else 0


if __name__ == '__main__':
    raise SystemExit(main())
