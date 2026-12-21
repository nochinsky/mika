"""Offline archive-content checks with tiny fake binaries/data, no model/network."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class Package(unittest.TestCase):
    def build(self, platform, change_speech=None, change_binary=None):
        temporary = tempfile.TemporaryDirectory(prefix='Mika package ü ')
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name)
        stage = root / 'stage'
        binary = stage / 'bin'
        binary.mkdir(parents=True)
        windows = platform == 'windows'
        (binary / ('mika.exe' if windows else 'mika')).write_bytes(b'app')
        (binary / 'mika-inference-test').write_bytes(b'must not ship')
        (binary / 'speech-model.gguf').write_bytes(b'downloaded ASR must not ship')
        if platform == 'linux':
            (stage / 'lib').mkdir()
            (stage / 'lib/libggml-cpu-test.so').write_bytes(b'test library')
        speech = binary / 'speech'
        speech.mkdir()
        (speech / 'silero-vad-v6.2-F32.gguf').write_bytes(b'tiny fake VAD')
        (speech / 'LICENSE.txt').write_text('test Silero notice')
        if change_speech:
            change_speech(speech)
        if change_binary:
            change_binary(binary)
        result = subprocess.run([sys.executable, ROOT / 'scripts/package.py', '--stage', stage,
                                 '--output', root / 'dist', '--platform', platform, '--version', 'vtest'],
                                capture_output=True, timeout=30)
        archive = root / 'dist' / ('mika-windows-x86_64.zip' if windows else
                                   'mika-macos-arm64.tar.gz' if platform == 'macos' else 'mika-linux-x86_64.tar.gz')
        return result, archive

    def test_payload_and_notices_but_no_validation_probe(self):
        for platform in ('linux', 'windows', 'macos'):
            result, archive = self.build(platform)
            self.assertEqual(result.returncode, 0, result.stderr)
            if platform != 'windows':
                with tarfile.open(archive) as bundle:
                    names = bundle.getnames()
                    version = bundle.extractfile('mika/VERSION').read()
            else:
                with zipfile.ZipFile(archive) as bundle:
                    names = bundle.namelist()
                    version = bundle.read('mika/VERSION')
            self.assertEqual(version, b'vtest\n')
            for notice in (ROOT / 'licenses').iterdir():
                self.assertIn('mika/licenses/' + notice.name, names)
            self.assertIn('mika/bin/speech/LICENSE.txt', names)
            self.assertEqual([name for name in names if name.endswith('.gguf')],
                             ['mika/bin/speech/silero-vad-v6.2-F32.gguf'])
            self.assertFalse(any('inference-test' in name for name in names))
            if platform == 'linux':
                self.assertIn('mika/lib/libggml-cpu-test.so', names)
            self.assertEqual(Path(str(archive) + '.sha256').read_text().split()[0],
                             hashlib.sha256(archive.read_bytes()).hexdigest())

    def test_linked_main_binary_or_bin_directory_is_rejected(self):
        for platform in ('linux', 'windows', 'macos'):
            for directory in (False, True):
                with self.subTest(platform=platform, directory=directory):
                    def change(binary):
                        item = binary if directory else binary / ('mika.exe' if platform == 'windows' else 'mika')
                        target = binary.parent / 'linked-target'
                        item.rename(target)
                        try:
                            item.symlink_to(target, target_is_directory=directory)
                        except (OSError, NotImplementedError) as error:
                            self.skipTest(str(error))
                    result, archive = self.build(platform, change_binary=change)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertFalse(archive.exists())

    def test_linked_library_inputs_are_rejected(self):
        for platform, name in (('linux', '../lib'), ('windows', 'dependency.dll')):
            with self.subTest(platform=platform):
                def change(binary):
                    item = binary / name
                    if not item.exists():
                        item.write_bytes(b'test dependency')
                    target = binary.parent / 'linked-library'
                    item.rename(target)
                    try:
                        item.symlink_to(target, target_is_directory=platform == 'linux')
                    except (OSError, NotImplementedError) as error:
                        self.skipTest(str(error))
                result, archive = self.build(platform, change_binary=change)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(archive.exists())

    @unittest.skipUnless(os.name == 'nt', 'Windows directory junctions')
    def test_junction_payload_roots_are_rejected(self):
        for name in ('', 'speech'):
            with self.subTest(junction=name):
                def change(binary):
                    item = binary / name
                    target = binary.parent / 'junction-target'
                    item.rename(target)
                    subprocess.run(['cmd.exe', '/d', '/c', 'mklink', '/J', str(item), str(target)],
                                   check=True, capture_output=True, timeout=10)
                result, archive = self.build('windows', change_binary=change)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(archive.exists())

    def test_empty_runtime_files_are_rejected(self):
        for name in ('mika', 'speech/silero-vad-v6.2-F32.gguf', 'speech/LICENSE.txt'):
            with self.subTest(empty=name):
                result, archive = self.build('linux', change_binary=lambda binary: (binary / name).write_bytes(b''))
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(archive.exists())

    def test_missing_speech_assets_are_rejected(self):
        for platform in ('linux', 'windows', 'macos'):
            for name in ('silero-vad-v6.2-F32.gguf', 'LICENSE.txt'):
                with self.subTest(platform=platform, name=name):
                    result, archive = self.build(
                        platform, change_speech=lambda speech: (speech / name).unlink())
                    self.assertNotEqual(result.returncode, 0)
                    self.assertFalse(archive.exists())
            result, archive = self.build(
                platform, change_speech=lambda speech: shutil.rmtree(speech))
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(archive.exists())

    def test_extra_speech_files_or_directories_are_rejected(self):
        for platform in ('linux', 'windows', 'macos'):
            for name in ('recording.wav', 'speech-model.gguf', '.private', 'extra'):
                with self.subTest(platform=platform, name=name):
                    def change(speech):
                        if name == 'extra':
                            (speech / name).mkdir()
                        else:
                            (speech / name).write_bytes(b'must not ship')
                    result, archive = self.build(platform, change_speech=change)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertFalse(archive.exists())

    def test_linked_speech_payload_or_members_are_rejected(self):
        for platform in ('linux', 'windows', 'macos'):
            for name in (None, 'silero-vad-v6.2-F32.gguf', 'LICENSE.txt'):
                with self.subTest(platform=platform, name=name):
                    def change(speech):
                        item = speech / name if name else speech
                        target = speech.parent / ('linked-' + (name or 'speech'))
                        item.rename(target)
                        try:
                            os.symlink(target, item, target_is_directory=name is None)
                        except (OSError, NotImplementedError) as error:
                            self.skipTest('Host cannot create test symlinks: ' + str(error))
                    result, archive = self.build(platform, change_speech=change)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertFalse(archive.exists())

    def test_directory_in_place_of_speech_file_is_rejected(self):
        def change(speech):
            (speech / 'LICENSE.txt').unlink()
            (speech / 'LICENSE.txt').mkdir()
        result, archive = self.build('linux', change_speech=change)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(archive.exists())


if __name__ == '__main__':
    unittest.main(verbosity=2)
