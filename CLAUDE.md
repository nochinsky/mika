# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What Mika is

A one-shot, offline English dictation CLI (C17): **run → speak → Enter → transcript on stdout → exit**, or `mika [--raw] FILE` to transcribe a WAV/FLAC/MP3 file of up to an hour. Read `GOAL.md` (scope, priorities, non-goals) and `docs/architecture.md` before changing runtime behavior. `GOAL.md` says to fix observed problems, not add speculative options or abstractions. Non-goals include model menus, GPU requirements, LLM rewriting, clipboard access, simulated typing and config wizards.

These contracts must not change:
- Transcript goes to stdout. Status and errors go to stderr, and status lines are hidden when stderr is redirected.
- Exit codes: `0` ok/help/version, `1` operational error (including a lost terminal or failed write), `2` bad args, `3` no speech, `130` cancelled or download declined.
- Enter finishes; Esc/Ctrl+C cancels and prints no transcript. Special keys such as arrows do nothing. Recording is capped at one hour and kept only in memory. If the microphone stops, what was recorded is transcribed with a warning on stderr (exit 0).
- File mode never opens the microphone and rejects (never truncates) files over one hour. It runs without a terminal, but the model download always needs terminal consent.
- No telemetry, uploads, saved recordings or background service. The only network access is the consented first-run model download.
- Dictated text and inference exception messages never appear in diagnostics.
- `--raw` only removes punctuation and capitals. Speech admission (Silero) still runs and is still verified.
- The installed app must never require Python. Python is only for tests and development tools.

## Build

Building needs no Python. The script-driven tests need Python 3.12+, standard library only.

Linux:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
./build/bin/mika
```

For the Mac (arm64, Homebrew OpenSSL/curl) and Windows (vcpkg, `x64-windows-static`, static CRT) configure lines, see `CONTRIBUTING.md`. The first configure fetches pinned native sources and Silero. Prepared data is cached in the build dir. The runtime payload directory `speech/` must sit beside the executable.

CMake options:
- `MIKA_NATIVE_CPU=ON`: host-tuned build, not portable.
- `MIKA_RELEASE_BUNDLE`: relocatable CPU-dispatched libs.
- `MIKA_SANITIZERS=ON`: ASan/UBSan on Mika-owned code.
- `MIKA_TEST_MODEL=/abs/path/model.gguf`: enables the opt-in real-model tests.

## Tests

The fast model-free suite needs no ML packages, weights or microphone. It uses its own CMake project in `tests/model-free/`, which reuses `cmake/Core.cmake` and `cmake/UnitTests.cmake`:

```sh
cmake -S tests/model-free -B build-model-free -DCMAKE_BUILD_TYPE=Release
cmake --build build-model-free --parallel 4
ctest --test-dir build-model-free --output-on-failure
```

To run the full suite in a normal build, use `ctest --test-dir build --output-on-failure`. Windows multi-config builds need `-C Release`. To run a single test, use `ctest --test-dir build -R '^cli$' --output-on-failure`. Test names are defined by `add_test` in `CMakeLists.txt` and `tests/model-free/CMakeLists.txt`.

Tests are a mix of C/C++ unit executables (`tests/*_unit.*`, `tests/unit.c`) and Python driver scripts (`tests/*.py`). Many of the Python scripts (`cli`, `download`, `installers`) receive built binary paths as arguments, so run them through ctest rather than directly. Installer and uninstaller tests are Linux-only, and the `macos-scripts` and `windows-console` tests are platform-gated. The default suite never downloads models or records audio. Linux CI also gates recognition accuracy on 100 public FLEURS clips (`tests/accuracy_cases.json`, baseline `tests/accuracy_baseline.json`), on 52 clips with numbers (`tests/accuracy_number_cases.json`, baseline `tests/accuracy_numbers_baseline.json`) and on the 100 clips joined into 20 longer passages (`tests/accuracy_passage_cases.json`, baseline `tests/accuracy_passages_baseline.json`). The passages also run with `--live`, which imitates dictation (baseline `tests/accuracy_live_baseline.json`). An intended accuracy change must re-record the affected baseline with `scripts/check_accuracy.py --record` in the same commit. Benchmarks and microphone or private-recording checks are documented in `docs/validation.md`. Keep private recordings out of Git and CI.

## Architecture

The runtime pipeline is orchestrated by `src/main.c`:
1. `main.c` parses args and opens the controlling terminal. Help and version return before audio or inference is initialized.
2. `model.c` asks for download consent on the terminal and downloads the Cohere Transcribe 2 Nano GGUF over HTTPS. It publishes the file atomically and verifies its size and SHA-256 (via `verify.c`) on every launch. The model pin is in `src/model.h`; the uninstallers and `scripts/guided_validation.py` repeat the file name. The previous model is deleted after its replacement is published.
3. `engine.c` initializes the pinned transcribe.cpp CPU backend and verifies the bundled Silero VAD (pin in `src/speech_asset.h`).
4. `audio.c` (miniaudio) and `pcm.c` capture mono 16 kHz float PCM. With a file argument, `audio_file.c` decodes it to the same format instead (before step 2, so bad files fail fast).
5. `engine.c` cuts the recording into pieces of up to 35 seconds by the model's own rule. A second thread transcribes finished pieces during recording and drafts the current one in pauses (`mika_engine_advance`), then does the rest after Enter (`mika_engine_finish`); the main thread keeps the terminal and microphone. Silero gates the recording and any digitally silent piece, then the speech model decodes greedily and writes punctuation and capitals itself. Dictated text may differ from that of the same audio as a file, but must not be less accurate. If a part hits the output limit, the incomplete text is printed with a warning on stderr.
6. With `--raw`, `raw_text.c` lowercases ASCII and drops punctuation at word edges. The probe `tests/inference.c` applies the same function.

Supporting modules:
- `platform.c` wraps all Windows/POSIX differences: terminal, signals, files, locks, threads and timing.
- `assets.c` finds files shipped beside the executable.

Report errors with `mika_error()`: it clears the status line and adds the `mika: ` prefix and newline.

CMake layout:
- `cmake/Core.cmake` holds the shared Mika-owned static libs and `mika_warnings()`: `-Wall -Wextra -Wpedantic -Wconversion -Wshadow`, or `/W4` on MSVC. Apply `mika_warnings()` to new targets.
- `cmake/Speech.cmake` downloads and bundles Silero, using the pin in `src/speech_asset.h`.

Test doubles:
- `tests/cli_stubs.c` links with `src/main.c` to build `mika-cli-fixture` with fake inference.
- `tests/fake-transcribe/` provides fake transcribe headers for the model-free build.

Release scripts: `scripts/package.py` and the `check_*` scripts build and validate release archives, with exact payload and notice inventories.

## Releases

- Bump the version in both `CMakeLists.txt` and `vcpkg.json`, and update `.github/release-notes.md` and the relevant docs.
- Release tags are immutable `vX.Y.Z`. Never rewrite or move a published tag.
- CI (`.github/workflows/build.yml`) builds native macOS arm64, Linux x86-64 (glibc 2.35) and Windows x64. The publish step requires all three archives and their checksums.
- Third-party model and dependency identities are pinned in source. Their notices are in `THIRD_PARTY_NOTICES.md` and `licenses/`, and `scripts/package.py` checks the notice inventory exactly.
