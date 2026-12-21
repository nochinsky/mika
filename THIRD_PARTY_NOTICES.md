# Third-party components

Mika uses the following independently licensed components. Original license texts
and notices are retained under [`licenses/`](licenses/). Mika's original code is
under [Apache 2.0 + NO CLAUDE](LICENSE); third-party components retain their own licenses.

| Component | Pinned source | License |
| --- | --- | --- |
| transcribe.cpp | [fcdf11ce393741db1bf7a84c9d3b6d74c6684866](https://github.com/handy-computer/transcribe.cpp/tree/fcdf11ce393741db1bf7a84c9d3b6d74c6684866) | MIT |
| ggml and bundled inference components | Vendored by the pinned transcribe.cpp archive | MIT and notices listed below |
| miniaudio | [9634bedb5b5a2ca38c1ee7108a9358a4e233f14d](https://github.com/mackron/miniaudio/tree/9634bedb5b5a2ca38c1ee7108a9358a4e233f14d) | Public domain or MIT-0, at the recipient's choice |
| Silero VAD v6.2 F32 GGUF | [GGUF revision a9b2d61c20ae4ddf3644edb34969e8185a485448](https://huggingface.co/handy-computer/silero-vad-v6.2-gguf/tree/a9b2d61c20ae4ddf3644edb34969e8185a485448) | MIT |
| Cohere Transcribe 2 Nano Q4_K_M | [GGUF revision e964315c3683c5c767418452ccce0819f455ac11](https://huggingface.co/handy-computer/cohere-transcribe-2.0-nano-gguf/tree/e964315c3683c5c767418452ccce0819f455ac11) | Apache-2.0 |

The speech model is derived from
[`CohereLabs/cohere-transcribe-2.0-nano`](https://huggingface.co/CohereLabs/cohere-transcribe-2.0-nano),
converted to GGUF and quantized by handy-computer. It is downloaded separately at
runtime, with user consent; the exact expected payload checksum is in `src/model.h`.

The required CPU speech-admission classifier is Silero VAD v6.2, converted to
F32 GGUF by handy-computer without retraining/fine-tuning. Its 1,241,056-byte asset
is pinned in `src/speech_asset.h`, bundled under `speech/`, and verified at build
time and every engine launch. `speech/LICENSE.txt` carries immutable provenance,
conversion notice and the complete MIT license; this is not Mika's own license.

Included documents:

- `licenses/transcribe.cpp-LICENSE.txt`
- `licenses/transcribe.cpp-THIRD-PARTY-LICENSES.md` (upstream bundled component notices)
- `licenses/ggml-LICENSE.txt`
- `licenses/miniaudio-LICENSE.txt`
- `licenses/cohere-transcribe-LICENSE.txt`
- `licenses/cohere-transcribe-NOTICE.txt`
- `licenses/silero-vad-LICENSE.txt`

The following dependencies are not vendored in this source repository. Release
packages statically link curl, OpenSSL libcrypto, and zlib via the pinned vcpkg
manifest, and include their notices under `licenses/dependencies/`:

- [libcurl](https://curl.se/docs/copyright.html), curl license.
- [OpenSSL libcrypto](https://www.openssl.org/source/license.html), Apache-2.0 for
  OpenSSL 3.x; OpenSSL 1.1.1 uses its older OpenSSL/SSLeay terms.
- The selected compiler's C/C++ runtimes and operating-system audio libraries.

Binary redistributors must preserve applicable dependency/model notices and comply
with the licenses of the actual linked or bundled versions. A native-optimized
build also has a machine-specific CPU instruction-set requirement; see README.
