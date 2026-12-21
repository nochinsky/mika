"""Offline tests of the public accuracy cases and regression gate. No model or downloads."""
import collections
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import check_accuracy as gate
import evaluate_spoken
import fetch_accuracy_audio
import number_forms
import select_accuracy_cases as selection

CASES = ROOT / 'tests/accuracy_cases.json'
NUMBER_CASES = ROOT / 'tests/accuracy_number_cases.json'
PASSAGE_CASES = ROOT / 'tests/accuracy_passage_cases.json'


def report(raw=0.10, formatted=0.12, flagged=(), failures=0, manifest='a' * 64, cases=100, missed=0, dropped=0):
    rows = [{'id': f'case-{i}', 'raw': {}, 'formatted': {}} for i in range(cases)]
    for i in range(missed):
        rows[i]['formatted']['critical_review_flags'] = [{'label': 'number: 40,000'}]
    for i in range(dropped):
        rows[i]['raw']['critical_review_flags'] = [{'label': 'sentence: 2'}]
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

    def test_missed_numbers_are_counted_apart_from_negations(self):
        summary = gate.summarize(report(missed=2))
        self.assertEqual(summary['numbers_missed'], {'raw': 0, 'formatted': 2})
        self.assertEqual(summary['negation_flagged_cases'], [])
        self.assertIn('2 numbers missed, up from 1', self.check(report(missed=2), report(missed=1))[0])
        self.assertEqual(self.check(report(missed=1), report(missed=2)), [])

    def test_dropped_sentences_fail_the_gate(self):
        summary = gate.summarize(report(dropped=2))
        self.assertEqual(summary['sentences_dropped'], {'raw': 2, 'formatted': 0})
        self.assertEqual(summary['negation_flagged_cases'], [])
        self.assertIn('2 sentences dropped, up from 1', self.check(report(dropped=2), report(dropped=1))[0])
        self.assertEqual(self.check(report(dropped=1), report(dropped=2)), [])

    def test_old_baseline_without_counts_still_works(self):
        baseline = gate.summarize(report())
        del baseline['numbers_missed'], baseline['sentences_dropped']
        self.assertEqual(gate.regressions(gate.summarize(report()), baseline), [])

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


class Numbers(unittest.TestCase):
    def test_spoken_forms(self):
        forms = number_forms.spoken_forms
        self.assertEqual(forms('117'), ['117', 'one hundred seventeen', 'one hundred and seventeen'])
        self.assertIn('nineteen eighty', forms('1980'))
        self.assertIn('one thousand nine hundred eighty', forms('1980'))
        self.assertIn('twenty sixteen', forms('2016'))
        self.assertIn('fifteen hundred', forms('1500'))
        self.assertEqual(forms('40,000'), ['40,000', '40000', 'forty thousand'])
        self.assertEqual(forms('21st'), ['21st', 'twenty first', 'twenty-first'])
        self.assertEqual(forms('12th'), ['12th', 'twelfth'])
        self.assertEqual(forms('1960s'), ['1960s', 'nineteen sixties'])
        self.assertEqual(forms('2.4'), ['2.4', 'two point four'])
        self.assertEqual(forms('45'), ['45', 'forty five', 'forty-five'])

    def test_only_clean_numbers_are_eligible(self):
        self.assertTrue(number_forms.eligible('Founded in 1980, it had 40,000 members (the 3rd largest).'))
        for messy in ('Use 802.11n at 2.4Ghz.', 'Open 10:00-11:00.', 'About ~500 francs.', 'F1 racing', 'No digits.'):
            self.assertFalse(number_forms.eligible(messy), messy)

    def test_every_accepted_form_is_in_a_declared_reference(self):
        variants, checks = number_forms.references_and_checks('In 1980, 40,000 people came; 45 left.')
        self.assertEqual([check['label'] for check in checks], ['number: 1980', 'number: 40,000', 'number: 45'])
        for check in checks:
            for form in [check['expected'], *check['acceptable']]:
                self.assertTrue(any(evaluate_spoken.phrase_present(form, variant) for variant in variants), form)

    def test_number_manifest_is_valid(self):
        manifest = evaluate_spoken.load_manifest(NUMBER_CASES)
        cases = manifest['cases']
        self.assertEqual(len(cases), 52)
        self.assertEqual(len({case['reference'] for case in cases}), 52)
        self.assertTrue(all(number_forms.eligible(case['reference']) for case in cases))
        self.assertEqual(sum(check['label'].startswith('number:') for case in cases
                             for check in case['critical_checks']), 68)
        self.assertEqual(manifest['source']['revision'], fetch_accuracy_audio.REVISION)
        main_references = {case['reference'] for case in json.loads(CASES.read_text(encoding='utf-8'))['cases']}
        self.assertFalse(main_references & {case['reference'] for case in cases})


class Passages(unittest.TestCase):
    def test_passages_join_every_main_clip_once(self):
        cases = json.loads(CASES.read_text(encoding='utf-8'))['cases']
        manifest = json.loads(PASSAGE_CASES.read_text(encoding='utf-8'))
        self.assertEqual(manifest['cases'], selection.passages(cases))
        self.assertEqual(len(evaluate_spoken.load_manifest(PASSAGE_CASES)['cases']), 20)
        clips = [clip for case in manifest['cases'] for clip in case['clips']]
        self.assertEqual(sorted(clips), sorted(Path(case['audio']).name for case in cases))
        self.assertTrue(all(len(case['sentences']) == 5 for case in manifest['cases']))

    def test_only_a_missing_sentence_is_flagged(self):
        sentences = ['The first sentence is here.', 'Birds still look like a dinosaur.', 'This one ends it.']
        dropped = lambda text: [flag['label'] for flag in evaluate_spoken.dropped_sentences(sentences, text)]
        self.assertEqual(dropped(' '.join(sentences).upper()), [])
        self.assertEqual(dropped('the first sentence is here birds still look like a dinner this one ends it'), [])
        self.assertEqual(dropped('the first sentence is here this one ends it'), ['sentence: 2'])
        self.assertEqual(dropped(''), ['sentence: 1', 'sentence: 2', 'sentence: 3'])
        case = {'reference': ' '.join(sentences), 'sentences': sentences}
        self.assertEqual([flag['label'] for flag in
                          evaluate_spoken.compare(case, 'the first sentence is here')['critical_review_flags']],
                         ['sentence: 2', 'sentence: 3'])

    def test_wavs_join_without_changing_samples(self):
        def wav(samples, layout=(3, 1, 16000, 64000, 4, 32), extra=b''):
            body = b'WAVE' + struct.pack('<4sIHHIIHH', b'fmt ', 16, *layout) + extra
            body += struct.pack('<4sI', b'data', len(samples)) + samples
            return struct.pack('<4sI', b'RIFF', len(body)) + body
        first, second = struct.pack('<2f', .5, -.25), struct.pack('<f', 1)
        fact = struct.pack('<4sII', b'fact', 4, 2)
        joined = fetch_accuracy_audio.join_wavs([wav(first, extra=fact), wav(second)])
        self.assertEqual(joined, wav(first + second))
        for bad in (b'junk', wav(first)[:-1], wav(first, (1, 1, 16000, 32000, 2, 16))):
            with self.assertRaises(ValueError):
                fetch_accuracy_audio.wav_samples(bad)


if __name__ == '__main__':
    unittest.main(verbosity=2)
