"""Actual public speech through both output modes, never a microphone."""
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from evaluate_spoken import words

probe, model, sample = [str(Path(value).resolve()) for value in sys.argv[1:]]


def run(*options):
    result = subprocess.run([probe, model, sample, *options], capture_output=True, encoding='utf-8', timeout=90)
    assert result.returncode == 0, result.stderr
    return result.stdout.strip()


raw, default = run('--raw'), run()
print(raw)
print(default)
assert 'ask not what your country can do for you' in raw, raw
assert raw == raw.lower() and not set(raw) & set('.,?!;:"'), raw
assert 'Americans' in default and default.endswith('.'), default
assert words(raw) == words(default), (raw, default)
print('PASS: punctuated default output; --raw keeps every word and drops punctuation and capitals')
