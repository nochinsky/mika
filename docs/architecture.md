# Architecture

Mika captures one recording, prints one transcript, and exits. The
[usage guide](usage.md) documents the terminal controls and exit codes.

## Runtime pipeline

1. `main.c` validates arguments and opens the controlling terminal. `model.c`
   asks for first-download consent on the terminal and verifies the speech model
   by size and SHA-256 on every dictation launch. Help and version return before
   opening audio or initializing inference.
2. `engine.c` initializes the pinned CPU backend and verifies the bundled Silero
   speech detector. Missing or damaged detector data stops dictation. Silero uses
   one thread, a 0.5 threshold, and no minimum speech duration.
3. `audio.c` and `pcm.c` capture mono 16 kHz float PCM from the default input,
   keeping up to an hour in memory (230 MB, used as it fills). With a file argument,
   `audio_file.c` instead decodes WAV, FLAC, or MP3 to the same format before the model is
   loaded, and rejects files over an hour. File mode needs no terminal,
   but the model download still needs terminal consent. The verified model file is memory-mapped, not copied, and must not be rewritten
   while Mika runs. Downloads publish a new file by atomic rename, so an open
   model is never changed in place.
4. `engine.c` cuts audio over 35 seconds into pieces at quiet points, by the speech
   model's own rule, and joins their text with spaces. A cut depends only on earlier
   audio, so while you speak a second thread transcribes each piece as soon as it is
   complete. The main thread keeps the terminal and the microphone.
5. While you speak, Silero also looks for pauses of half a second. In a pause Mika drafts
   the text of the current piece, so if Enter comes next, the text is ready. If you go on,
   the draft is redone in a later pause, once there is a quarter more speech. A draft of
   15 seconds or more that ends a sentence is kept and starts a new piece. Shorter pieces
   were less accurate, because the model needs context. Up to five seconds after the last
   word are dropped if Silero hears nothing like speech in them, because alone they would
   become an invented word.
6. Nothing is printed unless Silero detects speech in the recording. A piece that is
   mostly digital silence, such as from a muted microphone, also needs speech of its
   own, because the model invents text for silence. All other pieces reach the speech
   model verbatim, even if they are too quiet for Silero. The model writes text one
   token at a time, greedily, with punctuation and capitals included. A piece that
   reaches its output limit is cut short: Mika prints the text it has and warns on
   stderr that the transcript may be incomplete. Empty recognition and rejected
   non-speech return exit 3. An admission error returns 1.
7. With `--raw`, `raw_text.c` lowercases ASCII letters and drops punctuation at
   word edges. Characters inside a word, such as `don't` or `3.14`, stay.
8. Cleanup frees sessions before borrowed models and restores the terminal.
   Cancelling waits for the inference step in progress, which can take about a second.

The speech model is Cohere Transcribe 2 Nano Q4_K_M (Apache-2.0).
See the [speech model pin](../src/model.h) and [Silero pin](../src/speech_asset.h).
The first download by this version also deletes the Granite model that Mika 0.4.0
and earlier used, after the new model is verified. The consent prompt says so.

## Module boundaries

| Module | Responsibility |
| --- | --- |
| `main.c` | Orchestration, cancellation, cleanup, and transcript output |
| `platform.c` | Native Windows/POSIX terminal, signals, files, locks, threads, and timing |
| `verify.c` | Shared size and SHA-256 checks |
| `model.c` | Consented HTTPS download and verified atomic model publication |
| `assets.c` | Paths of files shipped beside the executable |
| `audio_file.c` | WAV, FLAC, and MP3 decoding to 16 kHz mono through miniaudio |
| `engine.c` | Speech admission and recognition through the pinned transcribe API |
| `raw_text.c` | `--raw`: removes punctuation and capitals from the transcript |

Libraries load from the executable's sibling payload. Dictated text and inference
exception messages stay out of diagnostics.

Loss of the controlling terminal aborts processing, including model downloads,
and returns exit 1. A failed download discards temporary data and preserves any
previous model. On POSIX, ignoring SIGPIPE lets Mika restore the terminal even
if an output pipe closes. A failed transcript write can leave bytes already
accepted by the output device.

## Recognition limits

Speech admission filters silence, noise, and tones. Quiet speech can still be
missed, and admitted speech can lose words or negations. The operating point is
provisional and should be tested beyond one speaker or public file. Clipping
loses information before decoding. The developer recorder can flag saturation.
See the [validation methods](validation.md) for test coverage and its limits.

## Build and distribution

CMake downloads the pinned sources and the Silero file, and refuses content that
does not match its SHA-256. The installed app uses that file directly. Packaging
requires exact payload and notice inventories, nonempty regular files, and roots
free of symlinks or Windows junctions. Platform installers use stock shell or
PowerShell tooling.

Native CI checks all three platform archives and their checksums before the
separately gated release step. See [build and release instructions](../CONTRIBUTING.md)
and [Mac hardware acceptance](macos.md#validation-status).
