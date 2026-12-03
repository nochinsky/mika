# Testing and measurement

Report software checks, file benchmarks, microphone startup, and natural
dictation separately. Each measures a different part of Mika.

## Fast model-free checks

Requires CMake 3.24+, C17/C++17, system libcurl 7.85+/OpenSSL Crypto 1.1.1+ and
Python 3.12+ standard library. No ML packages, downloaded weights, installed Mika
or microphone are needed.

```sh
cmake -S tests/model-free -B build-model-free -DCMAKE_BUILD_TYPE=Release
cmake --build build-model-free --parallel 4
ctest --test-dir build-model-free --output-on-failure
```

These checks exercise the shared core with fake inference, CLI and installer
fixtures, local HTTPS, and packaging. For ASan/UBSan on Mika-owned code, use a
separate build with `-DMIKA_SANITIZERS=ON` and run with
`ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`.

## Native and public-file tests

Build normally using [CONTRIBUTING.md](../CONTRIBUTING.md). Set `MIKA_TEST_MODEL`
to an existing verified Granite file to include raw/formatted speech, five-minute
processing and real admission checks:

```sh
cmake -S . -B build -DMIKA_TEST_MODEL=/absolute/path/to/model.gguf
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

Windows multi-config builds need `--config Release` and CTest `-C Release`.
Native CI also tests installed and relocated packages on all three platforms.
Microphone and desktop checks are covered by separate
[hardware acceptance](macos.md#validation-status).

The `speech-admission` test rejects nine synthetic non-speech inputs, admits five
public speech variants, and checks missing, truncated, and wrong-hash detector
data in raw and default modes. It alters only temporary test payloads.

## Accuracy on public speech

Linux CI scores recognition on 100 fixed clips of read English from
[FLEURS](https://huggingface.co/datasets/google/fleurs) (Conneau et al., 2022,
CC BY 4.0): 50 female and 50 male readers, one clip per sentence, about 10
seconds each. `scripts/select_accuracy_cases.py` chose them by a fixed rule
before any result was seen. Sentences with digits are excluded for now, because
spoken numbers have several valid spellings. The clips and their reference
transcripts are listed in [accuracy_cases.json](../tests/accuracy_cases.json).
The audio is downloaded from the pinned upstream archive and is not
redistributed.

```sh
python3 scripts/fetch_accuracy_audio.py --cache .accuracy-cache --output build/accuracy
python3 scripts/evaluate_spoken.py --probe build/bin/mika-inference-test \
  --model "$model" --manifest build/accuracy/manifest.json --output build/accuracy-report.json
python3 scripts/check_accuracy.py --report build/accuracy-report.json \
  --baseline tests/accuracy_baseline.json
```

The first command downloads a 290 MB archive once and caches it. The check
fails if raw or formatted word error rate rises by more than 0.5 percentage
points over [the baseline](../tests/accuracy_baseline.json), if a clip newly
loses a negation, or if pipeline or word-preservation failures increase. After
an intended improvement, record the new numbers with `--record` and commit the
baseline in the same change.

The first baseline (v0.4.0, Linux CI) is 6.5% word error rate on 2,191
words, raw and formatted alike, with no lost negations or pipeline failures.
This is read speech by volunteers on ordinary microphones. It tracks
regressions; it is not a measure of natural dictation, which the guided
collector below covers.

## File latency and memory

Example using an existing Linux model cache:

```sh
model="$HOME/.local/share/mika/models/granite-speech-5.0-470m-turboctc-Q4_K_M.gguf"
python3 scripts/benchmark_durations.py --probe build/bin/mika-inference-test \
  --model "$model" --sample build/_deps/transcribe-src/samples/jfk.wav \
  --runs 5 --durations 10 60 300 --cache-modes warm evict \
  --output build/durations-report.json
```

Fresh raw and default processes receive exact-length **repeated public audio**.
Timing spans verification through teardown, excluding terminal and microphone
work. Peak RSS is whole-process, normalized to KiB across platforms. Reports
omit transcripts.

`warm` uses ordinary filesystem caches. POSIX `evict` requests file-local
`POSIX_FADV_DONTNEED`, so shared pages and metadata can stay cached. This mode
is unavailable on Windows. Record power policy, background load, and run order.

The probe emits `speech_gate_ms`, `asr_ms`, and `speech_admitted` on stderr.
`benchmark_pipeline.py` measures one file with the same run and cache options.
See [formatter measurements](punctuation.md#build-and-measurement) and
[dated Linux results](laptop-validation.md).

## Microphone startup — Linux, explicit opt-in

```sh
python3 scripts/benchmark_microphone.py --binary build/bin/mika \
  --allow-microphone --runs 5 --listen-seconds 1.2 \
  --output build/microphone-report.json
```

The probe observes frame delivery through a private PTY, then sends Esc and
checks exit 130, empty stdout, and terminal restoration. It records timings and
child peak RSS via `wait4`. Audio and transcripts stay out of the report.

The model must already exist; first-download consent is declined. Limits are ten
runs and five seconds post-Listening per run, with process timeouts. Optional
`--cache-mode evict --model "$model"` requests file-local cache eviction; this is
not a runtime model override.

## Natural dictation — separate saved-audio consent

The guided collector is a **Linux-only developer tool** requiring ffmpeg with
PulseAudio support, a built inference probe and an existing verified model:

```sh
python3 scripts/guided_validation.py --consent-save-audio
```

It asks before capture, saves an ignored private session, and offers replay or
retakes before local evaluation. Choose the build and model with `--probe` and
`--model`, or run a pilot with `--cases negation numbers hesitation`. Keep a copy
of the probe and assets to compare builds on the same recordings.

The [12 predeclared prompts](../tests/spoken_prompt_cases.json) cover negations,
constraints, numbers, versions, literals, conditions, and corrections. Report
speaker and input coverage when interpreting results.

For direct collection and evaluation:

```sh
python3 scripts/record_spoken.py --consent-save-audio \
  --output-dir build-private-dictation/session-01
python3 scripts/evaluate_spoken.py --probe build/bin/mika-inference-test \
  --model "$model" --manifest build-private-dictation/session-01/manifest.json \
  --output build-private-dictation/session-01/report.json
```

Unlike installed Mika, this collector **saves private WAVs**. Obtain explicit
speaker consent first. New files use owner-only permissions; existing corpora are
never overwritten. Enter ends a take, with a default 20-second maximum; Ctrl+C
discards the unfinished take. Optional `--review` offers playback/retakes.

Listen for capture problems before recognition. A warning at 1% exact-limit PCM
samples indicates possible clipping, not recognition accuracy. Neither waveform
nor OS settings are changed. Lowering an already clipped file cannot restore it.
Incomplete manifests fail evaluation rather than silently omitting cases.

The evaluator reports micro-averaged WER, preservation/fallback, failures and
critical-phrase flags. WER can exceed 100% through insertions. Literal checks retain
internal punctuation/case; critical checks are exact-phrase flags, not semantic
judgments. Number/reference alternatives must be predeclared, not added after
seeing hypotheses. Review meaning-changing errors separately.

Reports omit transcripts by default. `--include-transcripts` explicitly saves them;
case IDs, audio hashes and system metadata remain private even without hypotheses.
Never commit/upload recordings, transcripts or private reports to Git, CI, releases
or delegated review. Retain/delete recordings according to the speaker's consent;
never remove an existing corpus merely to clean a build directory.
