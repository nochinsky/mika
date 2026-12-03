"""Real `mika FILE` end to end: decoding, resampling, model, admission and formatting.

Public sample only, never a microphone. Runs without a controlling terminal,
as a script or scheduled job would. The verified model is linked or copied
into a private data directory; the original is never modified.
"""
import array
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import wave

MIKA, MODEL, SAMPLE = [Path(arg).resolve() for arg in sys.argv[1:]]
PHRASE = 'ask not what your country can do for you'
# Mika looks for its pinned file name; CI stores the verified model under another.
MODEL_FILE = re.search(r'#define MIKA_MODEL_FILE "([^"]+)"',
                       (Path(__file__).resolve().parents[1] / 'src/model.h').read_text()).group(1)


def model_directory(home):
    if sys.platform == 'darwin':
        return home / 'Library/Application Support/Mika/models'
    return home / 'data/mika/models'


def stereo_48k(source, destination):
    """Linear 3x upsampling and channel duplication, exercising the real resampler."""
    with wave.open(str(source), 'rb') as audio:
        assert (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) == (1, 2, 16000)
        mono = array.array('h', audio.readframes(audio.getnframes()))
    if sys.byteorder != 'little':
        mono.byteswap()
    out = array.array('h')
    for i, value in enumerate(mono):
        following = mono[i + 1] if i + 1 < len(mono) else value
        for step in range(3):
            sample = int(round(value + (following - value) * step / 3))
            out.extend((sample, sample))
    if sys.byteorder != 'little':
        out.byteswap()
    with wave.open(str(destination), 'wb') as audio:
        audio.setparams((2, 2, 48000, 0, 'NONE', 'not compressed'))
        audio.writeframes(out.tobytes())


def run(home, *args):
    env = {**os.environ, 'HOME': str(home), 'XDG_DATA_HOME': str(home / 'data')}
    return subprocess.run([str(MIKA), *args], stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, timeout=120, env=env, start_new_session=True)


with tempfile.TemporaryDirectory(prefix='Mika file audio ü ') as directory:
    home = Path(directory)
    models = model_directory(home)
    models.mkdir(parents=True)
    try:
        os.link(MODEL, models / MODEL_FILE)
    except OSError:
        shutil.copy2(MODEL, models / MODEL_FILE)
    converted = home / '-jfk 48k stereo.wav'
    stereo_48k(SAMPLE, converted)

    for name, args in (('16k mono raw', ('--raw', str(SAMPLE))),
                       ('16k mono formatted', (str(SAMPLE),)),
                       ('48k stereo raw', ('--raw', '--', str(converted)))):
        result = run(home, *args)
        assert result.returncode == 0, (name, result.returncode, result.stderr)
        assert PHRASE in result.stdout.lower().replace(',', ''), (name, result.stdout)
        assert result.stdout.count('\n') == 1, (name, result.stdout)
        print('PASS:', name)

    silence = home / 'silence.wav'
    with wave.open(str(silence), 'wb') as audio:
        audio.setparams((1, 2, 16000, 0, 'NONE', 'not compressed'))
        audio.writeframes(bytes(2 * 16000 * 3))
    result = run(home, str(silence))
    assert (result.returncode, result.stdout) == (3, ''), (result.returncode, result.stdout, result.stderr)
    print('PASS: silent file is no speech')

    (models / MODEL_FILE).unlink()
    result = run(home, str(SAMPLE))
    assert (result.returncode, result.stdout) == (1, ''), (result.returncode, result.stdout, result.stderr)
    assert "Run 'mika' once in an" in result.stderr, result.stderr
    assert list(models.iterdir()) == [], list(models.iterdir())
    print('PASS: missing model without a terminal never downloads')
