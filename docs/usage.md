# Usage and troubleshooting

## Install and update

Choose the installer for your platform. Install as your regular user, then open
a new terminal if the `mika` command is missing. Archives and checksums are
available on the [releases page](https://github.com/nochinsky/mika/releases).

**Linux** (x86-64, glibc 2.35+)

```sh
curl -fsSL https://raw.githubusercontent.com/nochinsky/mika/main/install.sh | bash
```

**Windows** (10 or 11, x64)

```powershell
irm https://raw.githubusercontent.com/nochinsky/mika/main/install.ps1 | iex
```

**Mac** (Apple Silicon, macOS 14+, experimental)

```sh
curl -fsSL https://raw.githubusercontent.com/nochinsky/mika/main/install-macos.sh | bash
```

If macOS blocks the app, check the warning. [First-run approval](macos.md#first-run-security-approval)

To update, close Mika and run the same command again. The installer verifies the
archive checksum, repairs the command or PATH, and keeps the downloaded speech
model. It restores the previous app if replacement fails and retains recovery
files if restoration fails. Check your version with `mika --version`.

If a new version uses a different model, the next `mika` run in a terminal asks
before downloading it. Do this before relying on scripts or scheduled jobs.

| Variable | Use |
| --- | --- |
| `MIKA_VERSION` | Install a specific release, such as `v0.7.0`. |
| `MIKA_REINSTALL=1` | Repair an existing installation without downloading the speech model again. |
| `MIKA_ARCHIVE_PATH` | Install from a local archive with its adjacent `.sha256` file. |

Use the matching release's installer when installing from a local archive.
For a shell installer, put the variable before `bash`, as in
`MIKA_REINSTALL=1 bash install.sh` for a downloaded installer. In PowerShell, set
`$env:MIKA_REINSTALL = '1'` before running the script and clear it afterward with
`Remove-Item Env:MIKA_REINSTALL`.

## Recording

See the [quick start](../README.md) for controls and the recording limit. Mika
needs a terminal for keypresses, including when stdout is redirected. Pauses
leave recording active. Mika prints everything at the end and never saves the
recording, so for something you cannot repeat, record a file and transcribe that.
Cancellation during model loading or inference may take
a moment to finish. SSH sessions use the remote machine's audio inputs.

## Transcribing audio files

Pass a file instead of speaking: `mika talk.wav > talk.txt`. Mika reads WAV,
FLAC, and MP3, and converts any sample rate or channel count to the 16 kHz
mono audio it transcribes. Files longer than an hour are rejected rather
than cut short, and an hour can take a few minutes to transcribe. Other formats,
such as M4A or Ogg, need converting first, for example with `ffmpeg -i memo.m4a memo.wav`.

File mode never opens the microphone. It works without an interactive terminal,
so it runs from scripts and scheduled jobs once the model is downloaded. If the
model is missing, run `mika` once in a terminal to download it. In a terminal,
Esc or Ctrl+C still cancels. Use `mika -- -name.wav` for a file name that starts
with `-`.

## Microphone problems

Mika records from your system's default input. Select the microphone in your OS
sound settings and check the permissions for your platform:

- On **Mac**, allow your terminal under **System Settings → Privacy & Security → Microphone**.
- On **Linux**, check that the input works through ALSA or PulseAudio. PipeWire
  needs its PulseAudio compatibility layer and `libpulse` where applicable.
- On **Windows**, allow microphone access for desktop apps in Privacy settings.
- On **WSL**, check audio forwarding (such as WSLg) and Windows microphone access.

If Mika reports no audio arriving, it received no samples for five seconds.
Check the default input and permissions first. If the microphone stops while you
speak, Mika transcribes what it recorded until then and warns on stderr.

## Recognition

Mika transcribes while you speak, mostly in your pauses, so little is left to do
after Enter. Because of this, dictating something and transcribing a recording of it
can differ in a few words. Muted parts are skipped. Missing or
damaged speech-detection data requires a reinstall. The speech model writes
punctuation and capitals itself. `--raw` removes them and prints plain lowercase
words. If Mika warns that part of the recording could not be fully transcribed,
compare the text with what you said. Review names, numbers, and negations before
relying on any transcript.

## Where things are installed

| Platform | App | Speech model |
| --- | --- | --- |
| Linux | `${XDG_DATA_HOME:-$HOME/.local/share}/mika/app` | `mika/models` under the same data directory |
| Windows | `%LOCALAPPDATA%\Mika\app` | `%LOCALAPPDATA%\Mika\models` |
| Mac | `~/Library/Application Support/Mika/app` | `~/Library/Application Support/Mika/models` |

Linux falls back to `~/.local/share` when `XDG_DATA_HOME` is unset, empty, or
relative. On Linux and Mac the command is `~/.local/bin/mika`. On Windows the
installer adds the app's `bin` folder to user PATH.

## Uninstalling

Close Mika first. The uninstaller asks before removing the managed app, speech
model, command, and installer-managed PATH entries. Move personal files out of
the managed app folder before running it.

```sh
# Linux
curl -fsSL https://raw.githubusercontent.com/nochinsky/mika/main/uninstall.sh | bash

# Mac
curl -fsSL https://raw.githubusercontent.com/nochinsky/mika/main/uninstall-macos.sh | bash
```

```powershell
irm https://raw.githubusercontent.com/nochinsky/mika/main/uninstall.ps1 | iex
```

Set `MIKA_KEEP_MODEL=1` to retain the downloaded model or
`MIKA_UNINSTALL_YES=1` to skip confirmation. Downloaded scripts also accept
`--keep-model` and `--yes` on Linux and Mac, or `-KeepModel` and `-Yes` on Windows.

Use the same XDG data directory on Linux and Zsh settings on Linux or Mac as
you did for installation. The uninstallers identify managed files by ownership
markers. If removal is interrupted, address the reported error and run it again. On Mac, see
[installation recovery](macos.md#installation-layout-and-recovery).

## Models and privacy

Mika verifies the downloaded speech model before saving it and checks the
speech model and bundled Silero data on each dictation launch. `mika --help` shows the local model path. For an HTTPS
proxy with its own CA, point `CURL_CA_BUNDLE` at the PEM bundle. After an interrupted
download, delete leftover `.part.*` files only once no download is running.
[Model pins and runtime details](architecture.md)

## Using Mika in scripts

Dictation writes the transcript to stdout and status or errors to stderr. Mika
hides status lines when stderr is redirected.

| Exit code | Meaning |
| --- | --- |
| `0` | Transcript, help, or version printed |
| `1` | Operational error, including a lost terminal or failed write |
| `2` | Invalid arguments |
| `3` | No speech detected or recognized |
| `130` | Cancelled or model download declined |

Check the exit code before using captured text. A failed write can leave some
bytes on stdout. Success means Mika produced output. Review it before using
dictated text as a command.

```sh
if text="$(mika)"; then
    printf '%s\n' "$text"
fi

# Transcribe every WAV file in a folder, skipping files with no speech.
for file in recordings/*.wav; do
    mika -- "$file" > "${file%.wav}.txt" || rm -f "${file%.wav}.txt"
done
```
