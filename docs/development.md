# Developing GrooveKit

How to build, test and run GrooveKit from source. macOS on Apple silicon is the platform GrooveKit
is developed and released on. The Windows build is new: CI builds, tests and packages it on a
Windows runner, and it hasn't been used on a real PC yet (see [Windows](#windows)).

## What gets built

- **The engine** (`engine/`, C++20, CMake): `groovekit-engine`, a headless program that renders
  songs and serves the API, and GrooveKit's own plugins (`plugins/`, VST3). JUCE and Tracktion
  Engine come as a git submodule; the other libraries are downloaded by CMake on the first
  configure, so that step needs a network connection.
- **The schema, the MCP server, the UI and the website** (`schema/`, `mcp/`, `ui/`, `web/`): a pnpm
  workspace, TypeScript run by Node directly.
- **The app** (`ui/src-tauri/`, Rust): a Tauri shell around the UI that starts the engine.

## macOS

### Tools

The Xcode Command Line Tools are enough to build, test, run and package the app
(`xcode-select --install`). The full Xcode app is only needed to notarize a release on your own
Mac, which the release workflow does on GitHub instead.

```sh
brew install cmake ninja rust pnpm    # ccache too, if you rebuild often
```

Node 24 or newer (`brew install node`, or a version manager). pnpm's version is pinned in
`package.json` (`packageManager`).

### Getting the source

```sh
git clone https://github.com/NuFoundry/groovekit.git
cd groovekit
# Tracktion Engine refers to JUCE over SSH; this fetches it over HTTPS, so no GitHub key is needed.
git -c url."https://github.com/".insteadOf="git@github.com:" submodule update --init --recursive
pnpm install
```

### Build and test the engine

```sh
cmake --preset dev              # Debug, into build/dev (asan: with sanitizers; release: optimised, no tests)
cmake --build --preset dev      # the engine, its plugins and the tests; several minutes the first time
ctest --preset dev              # about 4 minutes
```

- With ccache: add `-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache
  -DCMAKE_OBJC_COMPILER_LAUNCHER=ccache -DCMAKE_OBJCXX_COMPILER_LAUNCHER=ccache` to the configure
  step, as CI does.
- Run the tests one after another, as above. Several at once (`ctest -j`) make the ones that
  measure timing fail.
- Six tests are skipped until the listening models are downloaded (in the app: Browser → Sample
  library). The tests marked `[hardware]` and `[digitakt]` need real devices and only run when
  asked for: `build/dev/engine/tests/gk_tests "[hardware]"`.
- A single test: `ctest --preset dev -R "part of its name"`.

### Test the rest

```sh
pnpm codegen:check                          # generated C++ and TypeScript match the schemas
pnpm test                                   # schema, MCP and UI tests; the MCP tests start the engine built above
pnpm --filter @groovekit/ui build           # the UI type-checks and builds
pnpm --filter web typecheck && pnpm --filter web build
```

The MCP tests use `build/dev/engine/groovekit-engine`, or the engine `GROOVEKIT_ENGINE` points to.

### Run

```sh
build/dev/engine/groovekit-engine render tests/songs/groove/song.json -o groove.wav --tail 2
build/dev/engine/groovekit-engine serve <project folder>     # the API, on a WebSocket

cd ui
pnpm dev          # the UI in the browser at http://localhost:5178, with an engine started for it
pnpm app          # the desktop app, in development
```

An engine that serves a project adds it to the app's recent projects and registers itself in the
app's data folder (`~/Library/Application Support/GrooveKit`). To try things without touching
your own, give the engine, the dev server or the app a scratch folder:
`GROOVEKIT_APP_DATA=/tmp/gk-scratch GROOVEKIT_PROJECT=/tmp/gk-scratch/song pnpm dev`.

### Package the app

```sh
cmake --preset release
cmake --build --preset release --target groovekit-engine
(cd ui && pnpm app:build)
```

The app lands in `ui/src-tauri/target/release/bundle/macos/GrooveKit.app`, with a `.dmg` in
`bundle/dmg`. It is signed ad hoc unless the signing variables in the README's "Signing releases"
are set. Building the `.dmg` arranges its window through Finder, which needs a logged-in desktop
session; `pnpm exec tauri build --bundles app` builds the app alone.

GrooveKit builds for Apple silicon only. An Intel or universal build isn't set up: the listening
runtime GrooveKit downloads is no longer published for Intel Macs.

## Windows

Status: the engine, the plugins, the tests, the MCP server and the app's shell have been ported,
and the `windows` job in `.github/workflows/ci.yml` builds, tests and packages them on a Windows
runner. Nobody has used GrooveKit on Windows yet. Known gaps:

- The port was written on a Mac and checked there with the cross-compile below; expect the
  Windows compiler and the tests on Windows to find more.
- Shortcuts are written for the Mac's ⌘. Many take Ctrl as well; they haven't all been checked.
- Audio goes through Windows' own audio system (WASAPI). ASIO is off: it needs Steinberg's ASIO
  SDK and its licence terms.
- Audio Units are the Mac's; on Windows the engine hosts VST3 only.
- The installer isn't signed, so Windows warns before running it.

### Tools

- Visual Studio 2022 or its Build Tools, with the "Desktop development with C++" workload (MSVC,
  the Windows SDK, CMake and Ninja).
- Git, Node 24 or newer, pnpm (`npm install -g pnpm`), and Rust from [rustup.rs](https://rustup.rs)
  (the default `x86_64-pc-windows-msvc` toolchain).
- WebView2, which Windows 11 has; the installer Tauri builds fetches it on Windows 10.

### Build, test and package

From the "x64 Native Tools Command Prompt for VS 2022", so the compiler is on the path:

```bat
git clone https://github.com/NuFoundry/groovekit.git
cd groovekit
git -c url."https://github.com/".insteadOf="git@github.com:" submodule update --init --recursive
pnpm install

cmake --preset dev -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
cmake --build --preset dev
ctest --preset dev

build\dev\engine\groovekit-engine.exe render tests\songs\groove\song.json -o groove.wav --tail 2
cd ui
pnpm dev
```

The installer:

```bat
cmake --preset release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
cmake --build --preset release --target groovekit-engine
cd ui
pnpm exec tauri build --bundles nsis
```

It lands in `ui\src-tauri\target\release\bundle\nsis`, and puts the Visual C++ runtime's
libraries beside the app, so it runs on a PC without them. The app's data folder on Windows is
`%APPDATA%\GrooveKit`.

An engine is asked to quit by a file, `<pid>.quit`, beside its registration in the app data
folder's `engines` (Windows has no signal for it): it then saves what its open plugins hold and
quits, as it does when the process that started it is gone.

### Checking the Windows build on a Mac

The Windows version compiles and links on a Mac with clang-cl and the Windows SDK, which catches
most of what the Windows compiler would reject, without running anything:

```sh
brew install llvm lld
cargo install xwin
xwin --accept-license splat --output ~/xwin          # the Windows SDK and C run-time, about 600 MB
XWIN_DIR=~/xwin cmake -B build/windows-check -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=cmake/windows-clang-cl.cmake
ninja -C build/windows-check -k 0
```

`-k 0` keeps going past what can't work on a Mac: the plugins' last step runs JUCE's
`juce_vst3_helper`, and listing the tests runs `gk_tests.exe`. With a stand-in for the first on
the `PATH` (a script of that name that prints `{}`), the plugins, the engine and the tests all
link. What this builds isn't for shipping.

## Plugin formats and their SDKs

- **VST3** (hosting, and GrooveKit's own plugins): the SDK is part of JUCE, in the submodule.
  Nothing to download or sign.
- **Audio Units** (hosting, macOS): part of macOS.
- **CLAP**: not hosted.
- **ASIO** (Windows audio drivers): not built in; see above.

## Continuous integration

`.github/workflows/ci.yml` runs on pull requests and pushes to `main`, unless they only change the
website, the docs or the repository's Markdown. Pull requests get the quick checks: the schema, MCP
and UI checks, the engine's optimised build with its tests and the MCP tests on macOS, and the
Windows build and tests. Pushes to `main` add the engine with sanitizers on macOS (about an hour
from a cold cache) and the Windows installer (kept as the `GrooveKit-Windows` artifact of the run);
both also run when the workflow is started by hand ("Run workflow" on the Actions tab). A new push
to a pull request cancels its running checks; runs on `main` finish. Compiler caches (ccache) are
saved by runs on `main` only, and pull requests start from them.

`pages.yml` builds and type-checks the website when `web/` changes, and publishes it from `main`.
`release.yml` builds, signs and publishes the macOS app when a version tag is pushed; Windows isn't
published yet. Dependabot (`.github/dependabot.yml`) proposes updates to the actions, the Node
packages and the Rust crates once a month, grouped.

## Dependencies

- Node packages are pinned exactly in each `package.json`; `pnpm -r outdated` lists what's newer.
- Rust crates: `cargo update` in `ui/src-tauri` moves them within their version ranges. Keep
  `tauri` there and `@tauri-apps/api` in `ui/package.json` on the same minor version.
- C++ libraries are pinned by tag or checksum in `CMakeLists.txt`. ONNX Runtime's version is also
  in `engine/src/listening/Models.cpp`, with the sizes of the files GrooveKit downloads.
- JUCE comes with the Tracktion Engine submodule (`engine/external/tracktion_engine`).
