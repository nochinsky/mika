# Contributing

Mika is a one-shot English dictation CLI. Read [the scope](GOAL.md) and
[architecture](docs/architecture.md) before changing runtime behavior. Keep changes
focused and preserve the transcript, cancellation, privacy and exit-code contracts.

## Build requirements

- **Mac:** Apple Silicon ARM64, macOS 14+, Xcode Command Line Tools; experimental.
- **Linux:** x86-64, C17/C++17 compiler and native development dependencies.
- **Windows:** x64, Visual Studio 2022 Desktop development with C++ and vcpkg.
- **All platforms:** CMake 3.24+, libcurl 7.85+, OpenSSL Crypto 1.1.1+. The
  script-driven tests also need Python 3.12+ (standard library only).

Neither the build nor the installed app needs Python. Initial
builds fetch pinned native sources and the Silero VAD, and cache them in the build
directory. Model and dependency identities are pinned in source; see
[notices](THIRD_PARTY_NOTICES.md).

### Mac

Homebrew may supply **developer-only** CMake, curl and OpenSSL dependencies:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DMIKA_NATIVE_CPU=OFF \
  -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)" \
  -DCURL_ROOT="$(brew --prefix curl)"
cmake --build build --parallel 4
./build/bin/mika
```

Mac uses one static CPU speech backend. See [Mac security and acceptance status](docs/macos.md).

### Linux

Install compiler, CMake, pkg-config, curl and OpenSSL development packages through
your package manager. ALSA/PulseAudio runtime libraries load dynamically; audio
headers are not required.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
./build/bin/mika
```

### Windows

From a developer PowerShell, adjust the vcpkg path:

```powershell
cmake -S . -B build -A x64 `
  -DCMAKE_TOOLCHAIN_FILE=C:/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build --config Release --parallel 4
.\build\bin\Release\mika.exe
```

Keep `speech/` beside the executable; every mode needs it. `MIKA_NATIVE_CPU=ON` optionally tunes a local speech
build to its host; do not distribute it to unrelated CPUs. A system-library build
is not a portable release bundle.

## Test and measure

```sh
ctest --test-dir build --output-on-failure
```

Multi-config Windows builds need `-C Release`. The `openssl` executable generates
local test certificates. See [validation](docs/validation.md) for model-free and
real-inference checks, file benchmarks, microphone timing, and private recordings.
Keep private data out of Git, CI, and release assets. Preserve reference data and
report failures when comparing changes.

## Install and release

`cmake --install build --prefix "$HOME/.local"` installs a source build, not an
installer-managed application. Move an existing regular `~/.local/bin/mika` aside
before switching to a release installer's symlink.

Portable builds follow [the workflow](.github/workflows/build.yml): native Mac
ARM64, Linux x86-64/glibc 2.35 and Windows x64, pinned static curl/crypto and the
bundled VAD data. The separately downloaded speech model is not packaged.

For a release:

1. Update `CMakeLists.txt`, `vcpkg.json`, release notes and relevant documentation.
2. Validate all three native jobs, model-free tests and installer/removal checks.
3. Push the matching immutable `vX.Y.Z` tag. Never rewrite published tags.
4. The publisher requires three archives and three checksums, validates embedded
   versions/hashes, uploads to a draft and makes it public/latest only after all
   six assets are uploaded.

Maintainers can also use **Actions → Build and test → Run workflow**, select
`main`, and enable **publish_release**. The same native jobs and release gates
run before the publisher creates the source version's tag at the tested commit
and publishes all six assets. The option defaults to false; ordinary manual
runs remain validation-only. Existing tags must already point to that exact
commit and are never moved. No local Git credentials are required for this route.

GitHub cancels the Mac job if no Mac is free within 15 minutes. `retry-mac.yml` then
starts it again, up to 12 times, and the release continues once it passes. To stop
that, cancel the run.

Mac remains experimental pending [hardware acceptance](docs/macos.md#validation-status).
Ad-hoc CI signing is not Developer ID signing or notarization. Dependency/model
updates must pin identities, preserve licenses and modification notices, and review
quality/resource changes on all platforms.
