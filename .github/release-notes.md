## Mika v0.7.1 — your recording is safer

### Fixed

- **Arrow keys no longer throw a recording away.** On Mac and Linux, pressing an arrow
  key, Delete or Home cancelled it, because those keys start with the same signal as
  Esc. They now do nothing. Esc and Ctrl+C still cancel.
- **A lost microphone no longer loses your words.** If it is unplugged or stops sending
  sound, Mika transcribes everything up to that point and warns you. Before, it threw
  the whole recording away.
- **No more hanging when the sound system freezes.**

### Changed

- **Mika no longer transcribes in your pauses**, which was new in v0.7.0. It saved up to
  0.4 seconds after a short dictation and 0.7 after a longer one, but only if you waited
  a moment before pressing Enter. It also used about 70% more CPU while you spoke, and
  the text could differ from that of the same audio as a file. That was not worth it.
- Mika still transcribes long dictations while you speak, in parts of up to 35 seconds.
  The one-hour limit and the accuracy stay the same.

| Time from Enter to the transcript | v0.7.0 | v0.7.1 |
| --- | ---: | ---: |
| 5 to 10 seconds of speech | 0.1 s | 0.5 s |
| 42 to 52 seconds | 0.3 s | 1 s |

Measured on a 4-core Linux machine with a virtual microphone, pressing Enter one second
after the last word.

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

The speech model is the same as since v0.5.0, so there is nothing new to download. If you
are updating from v0.4.0 or earlier, run `mika` once in a terminal first: it asks to
download the 335 MB model, and without a terminal it cannot ask and exits 1. Check the
update with `mika --version`, which should print `mika 0.7.1`.

Recognition can still mishear names, numbers and negations; review important
output. Mac support remains experimental, and binaries remain ad-hoc signed
rather than Developer ID-signed/notarized. See the
[Mac guide](https://github.com/nochinsky/mika/blob/v0.7.1/docs/macos.md) for security
approval and hardware acceptance limits.
