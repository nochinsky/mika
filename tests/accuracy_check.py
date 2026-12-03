"""Offline tests of the public accuracy cases and regression gate. No model or downloads."""
import collections
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import check_accuracy as gate
import evaluate_spoken
import fetch_accuracy_audio
import select_accuracy_cases as selection

CASES = ROOT / 'tests/accuracy_cases.json'


def report(raw=0.10, formatted=0.12, flagged=(), failures=0, manifest='a' * 64, cases=100):
    rows = [{'id': f'case-{i}', 'raw': {}, 'formatted': {}} for i in range(cases)]
    for identifier in flagged:
        rows.append({'id': identifier, 'raw': {'critical_review_flags': [{'label': 'negation: not'}]},
                     'formatted': {}})
    return {'manifest_sha256': manifest, 'cases': rows,
            'summary': {'cases': cases, 'pipeline_or_preservation_failures': failures,
                        'raw': {'wer': raw}, 'formatted': {'wer': formatted}}}


class Gate(unittest.TestCase):
    def check(self, current, baseline=None):
        return gate.regressions(gate.summarize(current), gate.summarize(baseline or report()))

    def test_unchanged_and_improved_pass(self):
        self.assertEqual(self.check(report()), [])
        self.assertEqual(self.check(report(raw=0.05, formatted=0.06)), [])
        self.assertEqual(self.check(report(raw=0.104, formatted=0.124)), [])

    def test_clear_regressions_fail(self):
        self.assertIn('raw WER', self.check(report(raw=0.106))[0])
        self.assertIn('formatted WER', self.check(report(formatted=0.126))[0])
        self.assertIn('fleurs-7-f', self.check(report(flagged=['fleurs-7-f']))[0])
        self.assertIn('failures rose', self.check(report(failures=1))[0])
        self.assertIn('no clip was scored', self.check(report(raw=None))[0])

    def test_known_negation_flags_do_not_fail_again(self):
        baseline = report(flagged=['fleurs-7-f'])
        self.assertEqual(self.check(report(flagged=['fleurs-7-f']), baseline), [])
        self.assertEqual(len(self.check(report(flagged=['fleurs-7-f', 'fleurs-9-m']), baseline)), 1)

    def test_changed_cases_require_a_new_baseline(self):
        self.assertIn('record a new baseline', self.check(report(manifest='b' * 64))[0])

    def test_record_then_check_through_the_command_line(self):
        with tempfile.TemporaryDirectory() as directory:
            current, baseline = Path(directory) / 'report.json', Path(directory) / 'baseline.json'
            current.write_text(json.dumps(report()))
            run = lambda *extra: subprocess.run([sys.executable, str(ROOT / 'scripts/check_accuracy.py'),
                                                 '--report', str(current), '--baseline', str(baseline), *extra],
                                                capture_output=True, text=True)
            self.assertEqual(run().returncode, 1)  # no baseline yet
            self.assertEqual(run('--record').returncode, 0)
            self.assertEqual(run().returncode, 0)
            current.write_text(json.dumps(report(raw=0.2)))
            result = run()
            self.assertEqual(result.returncode, 1)
            self.assertIn('REGRESSION', result.stdout)


class Cases(unittest.TestCase):
    def test_manifest_is_valid_and_balanced(self):
        manifest = evaluate_spoken.load_manifest(CASES)
        cases = manifest['cases']
        self.assertEqual(len(cases), 100)
        self.assertEqual(collections.Counter(case['id'][-1] for case in cases), {'f': 50, 'm': 50})
        self.assertEqual(len({case['reference'] for case in cases}), 100)
        self.assertFalse(any(any(ch.isdigit() for ch in case['reference']) for case in cases))
        self.assertEqual(manifest['source']['revision'], fetch_accuracy_audio.REVISION)

    def test_negation_checks_follow_the_references(self):
        for case in json.loads(CASES.read_text(encoding='utf-8'))['cases']:
            self.assertEqual(case['critical_checks'], selection.negation_checks(case['reference']), case['id'])

    def test_contractions_accept_their_expansion(self):
        self.assertEqual(selection.expand_contractions("They don't know; we can't."), 'They do not know; we cannot.')
        self.assertEqual(selection.negation_checks("We don't go, not ever."),
                         [{'label': "negation: don't", 'expected': "don't", 'acceptable': ['do not']},
                          {'label': 'negation: not', 'expected': 'not'}])


if __name__ == '__main__':
    unittest.main(verbosity=2)
