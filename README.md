# Mika

Talk, press Enter, get text. Mika is my small offline English dictation tool for
the terminal. It runs on Linux, Windows, and Apple Silicon Macs.

![Mika recording and transcribing speech in a terminal](docs/demo.svg)

Run `mika`, wait for **Listening**, and speak. Press **Enter** to print the
transcript to stdout, or **Esc** or **Ctrl+C** to cancel. Use `--raw` for
plain lowercase words without punctuation. To transcribe a recording instead, run
`mika talk.wav` (WAV, FLAC, or MP3, up to five minutes).

The first run asks before downloading the 335 MB speech model. After that,
transcription runs offline on your CPU. Recordings stay in memory and are capped
at five minutes.

- [Install, update, and troubleshoot](https://github.com/nochinsky/mika/blob/main/docs/usage.md)
- [Download a release](https://github.com/nochinsky/mika/releases)
- [Build and contribute](CONTRIBUTING.md)

Mac support is experimental. [Mac compatibility and first-run approval](https://github.com/nochinsky/mika/blob/main/docs/macos.md)

Mika is under [Apache 2.0 + NO CLAUDE](LICENSE): Apache 2.0 terms for everyone except Anthropic.
[Third-party notices](THIRD_PARTY_NOTICES.md)
