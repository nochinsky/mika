## Mika v0.5.0 — a more accurate speech model

Mika now uses Cohere Transcribe 2 Nano. It writes punctuation and capitals
itself, so the separate formatter is gone.

| Word errors on public test clips | v0.4.0 | v0.5.0 |
| --- | ---: | ---: |
| Read sentences | 6.5% | 4.0% |
| Sentences with numbers | 8.3% | 5.9% |
| Passages of about a minute | 7.6% | 4.6% |
| Meeting conversation, 15 speakers | 15.1% | 7.4% |

### What changes for you

- **One new download.** The next run in a terminal asks to download the 335 MB
  model. Once it is verified, Mika deletes the old one.
- **Much smaller app.** The archives are 14 MB for Linux, 9 MB for Windows and
  6 MB for Mac, down from 62, 56 and 54 MB.
- **`--raw`** now takes the normal transcript and removes the punctuation and
  capitals. The words are the same.
- **Speed is similar.** On a 4-core test machine, one minute of audio takes about
  3.2 seconds (was 2.7) and five minutes about 15 (was 12). Five minutes of audio
  needs about half the memory it did.
- **A warning instead of a silent gap.** If part of a recording cannot be fully
  transcribed, Mika prints what it has and says so on stderr.

### Build

- Building from source no longer needs Python.
- ONNX Runtime and SentencePiece are no longer used, and Mika's own code is all C.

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

Then run `mika` once in a terminal to download the new speech model. Do this
before any script or scheduled job that uses Mika, because without a terminal it
cannot ask and exits 1. Check the update with `mika --version`, which should
print `mika 0.5.0`.

Recognition can still mishear names, numbers and negations; review important
output. Mac support remains experimental, and binaries remain ad-hoc signed
rather than Developer ID-signed/notarized. See the
[Mac guide](https://github.com/nochinsky/mika/blob/v0.5.0/docs/macos.md) for security
approval and hardware acceptance limits.
