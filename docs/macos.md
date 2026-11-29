# Mac support

Mika supports **Apple Silicon with macOS 14 or later**. Mac support is
experimental. Recognition and formatting use the CPU. For commands and microphone
permissions, see the [usage guide](usage.md).

## First-run security approval

The executable and formatter libraries are ad-hoc signed. They lack Developer
ID signing and notarization, so macOS may block them.

For an unidentified-developer warning, use per-item approval only for an
official release you trust:

1. Run Mika and note the exact warning and blocked filename.
2. Open **System Settings → Privacy & Security** and scroll to **Security**.
3. Select **Open Anyway** for that item, confirm the prompt, and run Mika again.

A formatter library may require its own approval (`libonnxruntime.dylib` or
`libmika-fullstop.dylib`). Updates can require reapproval. Stop and investigate
malware or damage warnings. [Apple’s guidance on blocked apps](https://support.apple.com/en-us/102445)

For missing or corrupted files, see [repairing an installation](usage.md#install-and-update).

## Installation layout and recovery

The app and model live under `~/Library/Application Support/Mika/`. The command
is `~/.local/bin/mika`. See [installation locations](usage.md#where-things-are-installed).

The installer and uninstaller share an empty `.maintenance-lock` directory under
the Mika data directory. If a process was forcibly terminated, close Mika and
confirm no installer or uninstaller is running. Then remove only the empty lock
directory and retry.

## Validation status

Native ARM64 CI covers CPU inference on public audio, terminal behavior,
packaging, and install/remove transactions. A physical-Mac tester reported
successful capture, recognition, punctuation, and repeat launches after
approval. The report lacks exact OS, device, and artifact metadata.

Before promoting Mac support, record the OS, terminal, input, and artifact
identity. Check fresh-download approval, PATH, model consent, microphone
permission denial and recovery, natural dictation and silence, terminal
cancellation and redirection, and install/update/repair/removal recovery.
See [build instructions](../CONTRIBUTING.md) and
[automated package checks](../scripts/check_macos_package.py).
