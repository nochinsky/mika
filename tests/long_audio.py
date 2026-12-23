"""Opt-in 5-minute inference regression using only repeated public JFK audio.

This checks duration handling and speech near the end, not dictation accuracy.
No microphone, network request, or private recording is used.
"""
import array
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from evaluate_spoken import words

probe, model, sample = [str(Path(value).resolve()) for value in sys.argv[1:4]]
assert len(sys.argv) == 4
with wave.open(sample, 'rb') as reader:
    assert (reader.getnchannels(), reader.getsampwidth(), reader.getframerate()) == (1, 2, 16000)
    speech = reader.readframes(reader.getnframes())
slot_bytes = 12 * 16000 * 2
assert 0 < len(speech) <= slot_bytes
slot = speech + bytes(slot_bytes - len(speech))
with tempfile.TemporaryDirectory(prefix='mika public long-audio test ') as directory:
    audio = Path(directory) / 'five-minutes.wav'
    with wave.open(str(audio), 'wb') as writer:
        writer.setparams((1, 2, 16000, 0, 'NONE', 'not compressed'))
        for _ in range(25):
            writer.writeframesraw(slot)
    with wave.open(str(audio), 'rb') as reader:
        assert reader.getnframes() == 300 * 16000
    for mode in (['--live'], []):
        result = subprocess.run([probe, model, str(audio), '--raw', *mode], capture_output=True, text=True,
                                encoding='utf-8', errors='replace', timeout=480)
        assert result.returncode == 0, result.stderr
        text = re.sub(r'\s+', ' ', result.stdout.lower()).strip()
        # Introductory words vary with where the engine splits long audio; these stable
        # core phrases check all 25 slots, rather than accepting a truncated first minute.
        for phrase in ['your country can do for you', 'what you can do for your country']:
            assert text.count(phrase) == 25, (mode, phrase, text.count(phrase), text)
        assert text.endswith('what you can do for your country'), text[-200:]
        print(result.stderr.strip())
        print('PASS:', 'dictated' if mode else 'complete',
              '300-second input, all 25 public-speech segments represented, final phrase intact')
    formatted = subprocess.run([probe, model, str(audio)], capture_output=True,
                               text=True, encoding='utf-8', errors='strict', timeout=480)
    assert formatted.returncode == 0, formatted.stderr
    assert 'may be incomplete' not in formatted.stderr, formatted.stderr
    assert words(formatted.stdout) == words(result.stdout)
    assert formatted.stdout.count('.') > 10, formatted.stdout
    print(formatted.stderr.strip())
    print('PASS: same 300-second audio with punctuation; raw and default words match')
    # A muted microphone sends exact zeros, which the model answers with invented text.
    # These lengths leave at least one piece of the recording completely silent.
    for name, before, after in (('before', 45, 0), ('after', 0, 45)):
        muted = Path(directory) / f'muted-{name}.wav'
        with wave.open(str(muted), 'wb') as writer:
            writer.setparams((1, 2, 16000, 0, 'NONE', 'not compressed'))
            writer.writeframes(bytes(before * 32000) + speech + bytes(after * 32000))
        for mode in ([], ['--live']):
            result = subprocess.run([probe, model, str(muted), '--raw', *mode], capture_output=True, text=True,
                                    encoding='utf-8', errors='strict', timeout=120)
            assert result.returncode == 0, result.stderr
            heard = words(result.stdout)
            assert heard[-7:] == words('what you can do for your country') and len(heard) < 30, result.stdout
        print(f'PASS: 45 muted seconds {name} speech add no words')
    # The model still understands speech that is too quiet for the speech detector, so
    # it must not disappear when it follows louder speech. The lengths matter: the model
    # itself misses speech this quiet if most of it shares a piece with loud speech.
    faint = array.array('h', (round(value * 0.002) for value in array.array('h', speech))).tobytes()
    alone, after_loud = Path(directory) / 'faint.wav', Path(directory) / 'loud-then-faint.wav'
    for path, frames in ((alone, faint), (after_loud, speech * 2 + faint * 4)):
        with wave.open(str(path), 'wb') as writer:
            writer.setparams((1, 2, 16000, 0, 'NONE', 'not compressed'))
            writer.writeframes(frames)
    result = subprocess.run([probe, model, str(alone)], capture_output=True, timeout=120)
    assert result.returncode == 3, 'the quiet sample must be too quiet for the detector'
    for mode in ([], ['--live']):
        result = subprocess.run([probe, model, str(after_loud), '--raw', *mode], capture_output=True, text=True,
                                encoding='utf-8', errors='strict', timeout=120)
        assert result.returncode == 0, result.stderr
        assert ' '.join(words(result.stdout)).count('what you can do for your country') == 6, (mode, result.stdout)
    print('PASS: very quiet speech after louder speech is transcribed')
