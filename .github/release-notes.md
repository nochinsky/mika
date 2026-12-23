## Mika v0.6.0 — less waiting after Enter

Mika now transcribes finished parts of a long dictation while you are still
speaking. After Enter only the last part is left.

| Time from Enter to the transcript | v0.5.0 | v0.6.0 |
| --- | ---: | ---: |
| 11 seconds of speech | 0.6 s | 0.7 s |
| 1 minute | 3.3 s | 1.6 s |
| 2 minutes | 6.7 s | 1.4 s |

Medians of two or three runs on a 4-core Linux machine with a virtual microphone. The
wait depends on the length of the last part, which can be up to 35 seconds of speech.

### Fixes

- **No invented text on muted audio.** When a muted microphone sent complete silence
  for a long stretch, v0.5.0 could repeat a sentence nobody said. Parts without
  speech are now skipped.

### Good to know

- The transcripts are otherwise the same as in v0.5.0.
- Cancelling a long dictation with Esc can take about a second.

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

The speech model is the same as in v0.5.0, so there is nothing new to download. If you
are updating from v0.4.0 or earlier, run `mika` once in a terminal first: it asks to
download the 335 MB model, and without a terminal it cannot ask and exits 1. Check the
update with `mika --version`, which should print `mika 0.6.0`.

Recognition can still mishear names, numbers and negations; review important
output. Mac support remains experimental, and binaries remain ad-hoc signed
rather than Developer ID-signed/notarized. See the
[Mac guide](https://github.com/nochinsky/mika/blob/v0.6.0/docs/macos.md) for security
approval and hardware acceptance limits.
