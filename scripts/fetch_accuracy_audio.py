"""CI/developer-only: fetch the pinned FLEURS archive and extract the accuracy clips.

Writes OUTPUT/audio/*.wav and OUTPUT/manifest.json for evaluate_spoken.py.
Public read speech only (CC BY 4.0); nothing is uploaded or redistributed.
"""
import argparse
import json
from pathlib import Path
import tarfile

from asset_io import fetch

ROOT = Path(__file__).resolve().parents[1]
REVISION = '70bb2e84b976b7e960aa89f1c648e09c59f894dd'
ARCHIVE = (f'https://huggingface.co/datasets/google/fleurs/resolve/{REVISION}/data/en_us/audio/test.tar.gz',
           289851356, 'd9c2e37b41aacd41bc283554a0a82b5476b36887049774ecb2819dcaaa55a356')
MAX_CLIP_BYTES = 64 * 1024 * 1024


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache', required=True, type=Path, help='persistent download cache')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--cases', type=Path, default=ROOT / 'tests/accuracy_cases.json')
    args = parser.parse_args()
    manifest = json.loads(args.cases.read_text(encoding='utf-8'))
    if manifest['source']['revision'] != REVISION:
        raise SystemExit('Accuracy cases were selected from a different FLEURS revision')
    wanted = {Path(case['audio']).name for case in manifest['cases']}
    archive = fetch(args.cache, 'fleurs-en_us-test.tar.gz', ARCHIVE, timeout=900)
    audio = args.output / 'audio'
    audio.mkdir(parents=True, exist_ok=True)
    found = set()
    with tarfile.open(archive, 'r:gz') as source:
        for member in source:
            name = Path(member.name).name
            # Only selected regular files, written under a fixed name: no paths from the archive.
            if name not in wanted or not member.isfile() or member.size > MAX_CLIP_BYTES:
                continue
            data = source.extractfile(member).read()
            (audio / name).write_bytes(data)
            found.add(name)
    missing = sorted(wanted - found)
    if missing:
        raise SystemExit('Archive lacks selected clips: ' + ', '.join(missing[:5]))
    (args.output / 'manifest.json').write_text(json.dumps(manifest, indent=1, ensure_ascii=False) + '\n',
                                               encoding='utf-8')
    print(f'Prepared {len(found)} accuracy clips in {args.output}')


if __name__ == '__main__':
    main()
