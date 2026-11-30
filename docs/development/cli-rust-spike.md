# Rust authoring CLI feasibility spike

[Issue #59](https://github.com/jepemo/malvado/issues/59) tracks the
replacement of the C authoring CLI. The opt-in prototype exercises the
installed SDK boundary. The production command is still `malvado`, built
from C. The prototype has no public compatibility contract.

## Lua authoring in the prototype

The opt-in Rust command implements `new [--lang lua] PATH`,
`run [--headless] [PATH]`, `check [PATH]` for Lua, help, and version.
It bundles the same Lua starter as the C CLI. A graphical SDK with
installed LuaLS definitions also generates `.luarc.json`. The JSON
escaping preserves quotation marks or backslashes in SDK paths where
the host filesystem permits them.

File arguments bypass project detection. Directory operations check for
conflicts between C, Lua, and Rust markers. A recursive syntax check skips
hidden entries, links, and Windows junctions, then calls the native checker
for each regular Lua file. It checks the remaining files after a syntax
failure. Measure the process cost on large trees before choosing whether
the private checker needs batching.

## Managed C projects in the prototype

`new --lang c PATH` builds the same starter tree as the C CLI, including
the Android branch of its generated CMake project. On an installed
graphical SDK, `build [PATH]` and `check [PATH]` compile the Debug
`game` target from the project's working directory.
`run [PATH]` builds and starts that executable with the project working
directory and `MALVADO_GAME_DIR`. It forwards the game's exit status.

The Rust CLI checks SDK metadata, launchers, notices, and the installed
CMake package before building. It passes the package directory explicitly
so the managed build selects the SDK beside the authoring CLI. It reuses
the C CLI's `.malvado/build/.malvado-owner` marker and rejects unmanaged
or linked build directories. It starts the executable only after CMake
configures and builds successfully.

## Managed Rust projects in the prototype

`new --lang rust PATH` generates the Cargo project, starter, and Android
bridge with the installed SDK crate as a path dependency. It preserves the
existing SDK path constraints and escapes backslashes in the Cargo manifest.

For Rust projects, `check` calls `cargo check` and `build` and `run` call
`cargo build`. The CLI selects the native host reported by `rustc -vV`
and the `game` binary target. It supplies the relocated
`MALVADO_SDK_PREFIX` and keeps artifacts under `.malvado/rust`, even if
the environment or Cargo configuration selects a different target
directory. It recognizes the C CLI's Rust build ownership marker.
The installed Rust binding still performs the SDK version and ABI checks.
`run` starts the binary produced for that host only after Cargo succeeds.

## Diagnostics and FPG conversion in the prototype

`doctor` reports the embedded Lua release, development tools, Rust SDK
sources, graphics support, and the installed launchers and notices.
The Rust CLI checks these capabilities without executing development
tools. The command succeeds when optional capabilities are missing,
as in the C CLI.

`fpg-export [--transparent-zero] INPUT OUTPUT` is available in builds
with assets, including headless builds. The Rust CLI validates the public
arguments and runs the SDK companion's private
`--fpg-export 0|1 INPUT OUTPUT` mode. Both CLIs use the same native PNG and
manifest converter, including its destination and cleanup behavior.

## Desktop export in the prototype

`export [PATH]` packages Lua, C, or Rust games for the host. The default
destination is `dist/game`. On macOS, `export --app [--id ID] [PATH]`
creates a bundle at `dist/game.app` by default. An explicit destination
must have an existing parent directly at `dist` or outside the project.
The launcher and dependency notices come from the installed SDK.

The exporter preserves the existing exclusions and rejects reserved
root names, links, and special files. It checks Lua syntax or builds
the managed native target before copying the game. It assembles the
export in a private directory beside the destination and publishes it
with an exclusive host rename. The rename fails if another export
already owns the destination. The CLI removes the staging directory on
failure. The installed SDK fixture covers desktop packages, macOS
bundles, and concurrent publishers.

## Android export in the prototype

On macOS and Linux, the opt-in Rust CLI accepts the existing
`export --target android-arm64` options. It checks for conflicting
project markers and checks Lua syntax before launching the installed
Python packager. It supplies the configured engine version after the
forwarded arguments so a caller cannot replace the SDK version check.

The packager still handles target SDK and ABI validation, native C and
Rust cross builds, debug and release APKs, release AABs, signing and
exclusive publication. The Rust CLI forwards arguments and the caller's
environment, including the variables referenced by signing options.

## Compatibility baseline

Inventory taken from the production CLI and packaging at `44dad76`.
The [CLI reference](cli.md), [SDK guide](../site/sdk.md), and
[platform matrix](platforms.md) describe supported workflows.

| Command | Behavior the replacement must preserve |
| --- | --- |
| `new [--lang lua\|c\|rust] PATH` | Defaults to Lua. The language option precedes the path. `--c` and `--lang=…` are rejected. Project creation is exclusive and removes its own partial files on failure. Scaffolds include the current Lua entry and installed LuaLS paths when available, the C CMake target and Android branch, or the Rust Cargo manifest and Android bridge. |
| `run [--headless] [PATH]` | A project directory becomes the working directory. An explicit script keeps the caller's working directory. The script directory supplies local Lua modules and default asset paths in both forms. Keep the embedded Lua version, both entry forms, and native C/Rust build-and-run with the project directory. Headless mode applies to Lua. |
| `check [PATH]` | An explicit file uses Lua's text parser, reports `Syntax OK: PATH` on success, and never executes the chunk. Directory checks use language detection. Lua walks regular source files, skips hidden entries and links, limits nesting to 64, and fails when it finds no Lua files. C configures and builds `game`. Rust runs Cargo check. |
| `build [PATH]` | Builds managed C/Rust projects in Debug. C requires a graphical SDK with launchers and notices, CMake, and a compiler. Rust also requires the installed crate sources, Cargo and rustc. Retain ownership markers for `.malvado/build` and `.malvado/rust`, and the configuration and artifact locations that existing callers use. |
| `export [PATH]`, `export --app [--id ID] [PATH]` | Defaults to `dist/game` or `dist/game.app`. Bundles are macOS-only and use the existing bundle name and ID validation. The export launcher is chosen by project language. Preserve project, source, and build-tree exclusions per language, root reservations, required notices, and rejection of links and special files. Keep exclusive publication and cleanup of owned temporary files. An unsuccessful build cannot publish a stale binary. |
| `export --target android-arm64 …` | The target selection comes first. On macOS and Linux, the CLI invokes the SDK's existing Python packager. Preserve APK and release AAB, target SDK and ELF/profile validation, Lua syntax checks, C/Rust builds, manifest options, staging rules, and unsigned, debug, or explicit signing as applicable. |
| `doctor` | Reports Lua, CMake, Cargo, rustc, installed Rust sources, graphics, and the availability of export launchers and required notices. Missing optional capabilities still produce status 0. |
| `fpg-export [--transparent-zero] INPUT OUTPUT` | Available when assets are built. Preserve indexed PNG and JSON output, transparency, and destination safety through the existing converter. Works without graphics. |
| `help`, `-h`, `--help`, `--version` | Keep the aliases, status 0, the version sourced from CMake, and capability-aware help. |

Ordinary success returns 0. Operation failures generally return 1 and
command usage errors return 2. An ambiguous project returns 2. Managed
native builds normalize compiler failures to 1. Lua can terminate with
its own status, and C/Rust launch forwards the existing host process
status. Keep command-specific errors in the parity fixtures, including
diagnostics for invalid arguments, missing tools or SDK pieces,
unmanaged directories, and unavailable export modes.

Directory detection gives `main.lua` precedence over a complete C project
(`main.c` and `CMakeLists.txt`). A `Cargo.toml` combined with either entry
makes the project ambiguous. Explicit Lua file arguments bypass language
detection. A build without installed graphical tooling has fewer discovery
and build capabilities. Compare the graphical and headless variants.

The authoring CLI resolves installed launchers, notices, Rust crates,
LuaLS definitions, and Android tools from its executable and the SDK
layout. On Windows it uses the UTF-8 application manifest and handles
reparse points and command-line arguments through the existing native
code. Preserve executable suffixes, path behavior, shell-free argument
passing, and case-insensitive Windows reserved names. The Cargo child
selects the rustc host and a separate target directory with
`RUSTUP_AUTO_INSTALL=0` and `MALVADO_SDK_PREFIX`. Native game children receive
`MALVADO_GAME_DIR`. Keep the caller's tool-discovery environment. The Rust
Android packager also uses `MALVADO_ANDROID_NDK` and
`MALVADO_ANDROID_RUNNER`; the installed wrapper forwards SDK paths, bundle
tools, NDK and probe-runner options, manifest settings, and the names of
signing password variables. Keep password values in the environment.
The [Android reference](cli.md#android-apk-export-lua) and
[packager parser](../../tools/android_export.py) detail the flags and constraints.

[#27](https://github.com/jepemo/malvado/issues/27) and
[#19](https://github.com/jepemo/malvado/issues/19) are closed and their language
and asset-path contracts are included above.
[#54](https://github.com/jepemo/malvado/issues/54) and
[#55](https://github.com/jepemo/malvado/issues/55) were open at the spike.
Check main again before cutover for doctor, IDE integration, and SDK update
changes. The [project tools proposal](../roadmap/project-tools.md) remains
the home for future tooling.

## Prototype boundary

- CMake invokes a separate, dependency-free Cargo crate when
  `MALVADO_BUILD_CLI_SPIKE=ON` in a native desktop Lua build. It installs
  `malvado-cli-spike` in the SDK binary directory and the existing
  `malvado-run` in the SDK private executable directory. Paths use relative
  GNUInstallDirs. C-only and cross builds skip the spike.
- The Rust CLI locates the SDK metadata from its own executable and checks
  the version. It invokes the companion by an absolute path derived from
  that same executable. The companion owns the Lua VM, scheduler, graphics,
  modules, and asset path resolution. On Unix the CLI replaces its process
  with the runner. On Windows it starts a child and waits for its exit
  code. Windows console control events and Unicode paths still need a
  native verification run.
- The companion accepts `[--headless] FILE` for launch and
  `--check-lua FILE` for syntax. Both C command paths use the same
  `luaL_loadfilex(..., "t")` implementation. This mode is private to
  the opt-in build. The Rust CLI owns project detection and recursive
  traversal.
- Keep FPG conversion in C behind its private helper mode. Palette
  handling, validation, and failure cleanup use the existing converter.
  Defer an FFI boundary unless a measured process boundary cost warrants
  it. The prototype tests the installed SDK metadata version. Before
  cutover, define how to identify a mismatched companion and verify its
  target and capabilities.
- Continue using CMake for managed C builds, Cargo for Rust game builds,
  and Python for Android packaging. Keep the host CLI crate independent
  of the gameplay crates. The eventual host SDK build will require the
  pinned Rust toolchain. Installed Lua authoring and launch must work
  without build tools. Keep the private helper out of target runtimes
  and exported games.

## Reproduce and evaluate

With the repository's CMake, Rust, and Python tools available, configure and
install an opt-in build. CTest installs and relocates the SDK in a temporary
directory and runs the prototype with an empty PATH. The test compares C
and Rust scaffolding and checks the prototype's project selection, recursive
syntax checks, and launch of bounded Lua fixtures.

```sh
cmake -S . -B build-cli-spike -DCMAKE_BUILD_TYPE=Release -DMALVADO_BUILD_CLI_SPIKE=ON
cmake --build build-cli-spike --config Release --parallel
mise exec -- ctest --test-dir build-cli-spike -C Release -R '^(cli_project|cli_spike_installed)$' --output-on-failure
mise run clean-builds
```

Use `-DMALVADO_VISUAL_TESTS=ON` with a display and run
`ctest --test-dir build-cli-spike -C Release -R '^visual_cli_spike_installed$'`
to check graphical launch. Use `-DMALVADO_BUILD_RAYLIB=OFF -DMALVADO_BUILD_ASSETS=OFF`
for the minimal Lua SDK. The test covers spaces and Unicode in SDK and game
paths, file and directory working directories, local modules, inherited
environment, status 37, missing and incompatible metadata, no PATH
fallback for the helper, and Unix SIGINT delivery. Syntax failure and
lack of script side effects are tested separately.

The macOS arm64 Release spike measured about 0.9 seconds for the first
Cargo compilation. The prototype executable was 477,488 bytes and the
Lua runner was 2,080,696 bytes. The existing C CLI was 2,099,864 bytes.
Installing the two probe files alongside the C CLI added about 2.56 MB
uncompressed. The prototype has about 110 lines of Rust and no external
crate dependencies. The three main C authoring sources have about 1,500
lines and cover the full command set. Repeat the build and size comparison
on the parity candidate with the same profiles and capabilities.

## Gate before replacement

The proof of concept establishes the runner boundary on the verified host.
CI runs the installed probe with a headless SDK on Linux and graphical
SDKs on Linux and Windows. The graphical SDK tests exercise installed
C and Rust builds and the Lua commands without requiring a window.
Complete the following checks before switching production:

1. Run the installed spike on Linux and Windows, including Windows console
   interruption and UTF-8 paths. Verify a clean packaged SDK and the
   installer with the helper layout. Confirm native C-only builds and
   Android targets do not require host Cargo.
2. Compare generated projects, language resolution, diagnostics, exit
   statuses, build failures, and managed directories against the C CLI.
   Run `cli_project`, `native_cli.cmake`, `rust_cli.py`, `windows_cli.py`,
   `fpg_cli.py`, and installed SDK and installer checks. Add structured
   template/configuration fixtures for escaping and cleanup.
3. Compare actual native folders, macOS apps, and Android APK/AAB
   workflows, including signatures, destination collisions, permissions,
   link handling, and target SDK identity. Keep platform-specific
   publication primitives where necessary. Use the existing emulator
   checks and report physical-device limits.
4. After parity, switch the public executable, remove superseded C
   authoring code, and add the helper to the host SDK package gates.
   Update source prerequisites, user documentation, the platform matrix,
   installer and release instructions, and record full size, build, and
   dependency comparisons.
