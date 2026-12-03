## Mika v0.4.0 — transcribe audio files

Mika can now transcribe a recording as well as live dictation:

```sh
mika talk.wav > talk.txt
```

### New: file input

- `mika [--raw] FILE` transcribes a WAV, FLAC or MP3 file of up to five minutes,
  at any sample rate or channel count. Other formats, such as M4A or Ogg, need
  converting first, for example `ffmpeg -i memo.m4a memo.wav`.
- Files go through the same speech detection, recognition and formatting as
  dictation, with the same output and exit codes: the transcript on stdout,
  `3` when there is no speech, and `--raw` to skip formatting.
- Files longer than five minutes are rejected with an error rather than cut
  short. Unreadable or unsupported files fail before the model is checked.
- File mode never opens the microphone and needs no interactive terminal, so it
  works from scripts and scheduled jobs once the model is downloaded. The model
  download still asks for consent in a terminal; without one, Mika exits 1 and
  asks for one interactive run. In a terminal, Esc or Ctrl+C still cancels.
- Use `mika -- -name.wav` for a file name that starts with `-`.

### Fixes

- The Windows installer now replaces an existing app folder only when it carries
  Mika's ownership markers, so it cannot overwrite unrelated data.

### Build and documentation

- Fetch ONNX Runtime headers and notices from the pinned NuGet package.
- Rewrite the README and usage guide in plain language, with a terminal demo.
- Run CI on an active macOS runner, test the real decoder on all three platforms
  and add an end-to-end file transcription test with the real model.

### Update

Close Mika and rerun your platform's installer:

**Windows — PowerShell**

```powershell
irm https://raw.githubusercontent.com/nochinsky/mika/main/install.ps1 | iex
```

**Linux — x86-64, glibc 2.35+**

```sh
curl -fsSL https://raw.githubusercontent.com/nochinsky/mika/main/install.sh | bash
```

**Mac — experimental Apple Silicon ARM64, macOS 14+**

```sh
curl -fsSL https://raw.githubusercontent.com/nochinsky/mika/main/install-macos.sh | bash
```

The downloaded Granite speech model is reused. Check the update with
`mika --version`, which should print `mika 0.4.0`.

Recognition can still mishear names, numbers and negations; review important
output. Mac support remains experimental, and binaries remain ad-hoc signed
rather than Developer ID-signed/notarized. See the
[Mac guide](https://github.com/nochinsky/mika/blob/v0.4.0/docs/macos.md) for security
approval and hardware acceptance limits.
