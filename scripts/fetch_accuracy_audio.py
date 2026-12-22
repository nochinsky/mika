"""CI/developer-only: fetch the pinned FLEURS archive and extract the accuracy clips.

Writes OUTPUT/audio/*.wav and OUTPUT/manifest.json for evaluate_spoken.py. A case
that lists several clips is written as one file with the clips joined end to end.
Public read speech only (CC BY 4.0); nothing is uploaded or redistributed.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import tarfile
import urllib.request


ROOT = Path(__file__).resolve().parents[1]
REVISION = '70bb2e84b976b7e960aa89f1c648e09c59f894dd'
ARCHIVE_URL = f'https://huggingface.co/datasets/google/fleurs/resolve/{REVISION}/data/en_us/audio/test.tar.gz'
ARCHIVE_SHA256 = 'd9c2e37b41aacd41bc283554a0a82b5476b36887049774ecb2819dcaaa55a356'
MAX_CLIP_BYTES = 64 * 1024 * 1024


def verified(path):
    with path.open('rb') as archive:
        return hashlib.file_digest(archive, 'sha256').hexdigest() == ARCHIVE_SHA256


def fetch_archive(cache):
    archive = cache / 'fleurs-en_us-test.tar.gz'
    if archive.is_file() and verified(archive):
        return archive
    cache.mkdir(parents=True, exist_ok=True)
    partial = archive.with_suffix('.part')
    print('Downloading the 290 MB FLEURS archive', flush=True)
    with urllib.request.urlopen(ARCHIVE_URL, timeout=30) as response, partial.open('wb') as output:
        shutil.copyfileobj(response, output)
    if not verified(partial):
        partial.unlink()
        raise SystemExit('The downloaded FLEURS archive does not match its pinned SHA-256')
    os.replace(partial, archive)
    return archive


def wav_samples(data):
    """Return the raw samples of a mono 16 kHz float32 WAV, the only format FLEURS uses."""
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError('Not a WAV file')
    layout, position = None, 12
    while position + 8 <= len(data):
        kind, size = data[position:position + 4], struct.unpack_from('<I', data, position + 4)[0]
        body = data[position + 8:position + 8 + size]
        if len(body) != size:
            raise ValueError('Truncated WAV chunk')
        if kind == b'fmt ':
            layout = struct.unpack_from('<HHIIHH', body)
        elif kind == b'data':
            if layout != (3, 1, 16000, 64000, 4, 32) or size % 4:
                raise ValueError('Expected mono 16 kHz float32 samples')
            return body
        position += 8 + size + size % 2
    raise ValueError('WAV file has no samples')


def join_wavs(clips):
    samples = b''.join(wav_samples(clip) for clip in clips)
    layout = struct.pack('<4sIHHIIHH', b'fmt ', 16, 3, 1, 16000, 64000, 4, 32)
    body = b'WAVE' + layout + struct.pack('<4sI', b'data', len(samples)) + samples
    return struct.pack('<4sI', b'RIFF', len(body)) + body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache', required=True, type=Path, help='persistent download cache')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--cases', type=Path, default=ROOT / 'tests/accuracy_cases.json')
    args = parser.parse_args()
    manifest = json.loads(args.cases.read_text(encoding='utf-8'))
    if manifest['source']['revision'] != REVISION:
        raise SystemExit('Accuracy cases were selected from a different FLEURS revision')
    sources = {Path(case['audio']).name: case.get('clips') or [Path(case['audio']).name]
               for case in manifest['cases']}
    wanted = {name for names in sources.values() for name in names}
    archive = fetch_archive(args.cache)
    audio = args.output / 'audio'
    audio.mkdir(parents=True, exist_ok=True)
    found = {}
    with tarfile.open(archive, 'r:gz') as source:
        for member in source:
            name = Path(member.name).name
            # Only selected regular files, written under a fixed name: no paths from the archive.
            if name not in wanted or not member.isfile() or member.size > MAX_CLIP_BYTES:
                continue
            found[name] = source.extractfile(member).read()
    missing = sorted(wanted - found.keys())
    if missing:
        raise SystemExit('Archive lacks selected clips: ' + ', '.join(missing[:5]))
    for name, clips in sources.items():
        data = found[clips[0]] if len(clips) == 1 else join_wavs([found[clip] for clip in clips])
        (audio / name).write_bytes(data)
    (args.output / 'manifest.json').write_text(json.dumps(manifest, indent=1, ensure_ascii=False) + '\n',
                                               encoding='utf-8')
    print(f'Prepared {len(sources)} accuracy clips in {args.output}')


if __name__ == '__main__':
    main()
