## Mika v0.7.0 — transcribes while you speak, for up to an hour

Mika now transcribes in your pauses. When you press Enter, the text is often ready.

| Time from Enter to the transcript | v0.6.0 | v0.7.0 |
| --- | ---: | ---: |
| 5 to 10 seconds of speech | 0.5 s | 0.1 s |
| 42 to 52 seconds | 1.0 s | 0.3 s |

Medians of five and three recordings on a 4-core Linux machine with a virtual microphone,
pressing Enter one second after the last word. If you press it at once, or speak without
pauses, the gain is smaller.

### Also new

- **Up to one hour instead of five minutes**, for dictation and for audio files.
- **No invented word at the end.** In recordings over 35 seconds, a moment of background
  noise after the last word could rarely become a word nobody said, such as "Okay." It is
  now dropped.

### Good to know

- Dictation uses more CPU while you speak, about 0.4 of one core instead of 0.25.
- The text is as accurate as before, but dictating something and transcribing a file of
  it can now differ in a few words.
- Mika never saves a recording. If something goes wrong during a long dictation, it is
  gone. Record a file first if you cannot repeat it.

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

The speech model is the same as in v0.5.0 and v0.6.0, so there is nothing new to download. If you
are updating from v0.4.0 or earlier, run `mika` once in a terminal first: it asks to
download the 335 MB model, and without a terminal it cannot ask and exits 1. Check the
update with `mika --version`, which should print `mika 0.7.0`.

Recognition can still mishear names, numbers and negations; review important
output. Mac support remains experimental, and binaries remain ad-hoc signed
rather than Developer ID-signed/notarized. See the
[Mac guide](https://github.com/nochinsky/mika/blob/v0.7.0/docs/macos.md) for security
approval and hardware acceptance limits.
