# Authoring CLI architecture

See the [project manifest reference](project-manifest.md) for the canonical
schema and command scope.

The `malvado` command is built from `tools/cli`. It discovers projects
and the installed SDK, creates project files, runs managed build tools
and packages desktop games. It delegates Android packaging to the
installed Python tools. The [CLI reference](cli.md) describes the
commands and supported targets.

## Native companion

The C engine, game launchers and Lua runtime use their existing entry
points. The desktop SDK installs the Rust CLI in `bin` and the native
`malvado-run` companion in `libexec/malvado` with the default layout.
The CLI resolves the companion and SDK metadata relative to its own
executable. It checks the SDK version and sends that version to the
companion before a Lua launch, syntax check or FPG conversion.

The companion uses the embedded Lua runtime for graphical and headless
launch. Its syntax-only operation loads text through the native Lua
parser without executing the chunk. FPG conversion uses the native
converter when asset support is enabled. The private companion is
internal to the SDK. Exported players use the existing game launchers.

The build tree places the authoring CLI beside the native runner and
records its version in `malvado-build-info.txt`. Install the SDK to use
its export launchers, notices, LuaLS types and Rust crate sources.
Build-tree markers stay in the build tree.

## Build and verification

A native desktop Lua build uses Cargo and rustc from the repository's
pinned toolchain. The authoring crate uses locked third-party dependencies.
CMake fetches the locked crates during configuration, then builds the CLI
and runs its lint command in locked, offline mode. It packages the compiled CLI
and its companion so SDK users can create, check and run Lua projects
with the prebuilt SDK and without a Rust toolchain or C compiler.

Configure with `-DMALVADO_BUILD_CLI=OFF` to build the Lua runtime without
the authoring tools. C-only builds and cross-compiled target runtimes skip
the host CLI. To verify the authoring CLI and a relocated SDK, run:

```sh
mise run test
cargo fmt --manifest-path tools/cli/Cargo.toml --check
cmake --build build --target malvado-cli-lint
mise run test-headless-no-cargo
mise run clean-builds
```

The installed SDK fixture exercises spawning without build tools,
native and Cargo builds, Lua entry forms, missing and mismatched SDK
pieces, desktop exports, and Android option routing. The
[CI guide](ci.md) describes the full platform gate and Android emulator
tests.

## Filesystem and packaging

Desktop exports use an exclusive host rename after copying the package
to a temporary directory beside its destination. The Rust implementation
uses the native filesystem publication operations on Linux, macOS and
Windows. Android uses the existing Python packager for target SDK
validation, signing and exclusive publication.

Read the [feasibility PR](https://github.com/jepemo/malvado/pull/99) for
the original runner and SDK packaging experiments.

## Migration measurements

The macOS arm64 Release builds used the same Lua, raylib and cJSON sources
and build options. The comparison uses the [last C CLI revision](https://github.com/jepemo/malvado/commit/c3af572267cf37fe38e569a82efe910cec03b748)
before the cutover.

| Artifact | C authoring CLI | Rust authoring CLI |
| --- | ---: | ---: |
| Public executable | 2,134,264 bytes | 618,656 bytes |
| Installed private Lua runner | Included in the public executable | 2,098,760 bytes |
| Compressed desktop SDK | 3,192,950 bytes | 3,430,189 bytes |

The removed host C sources and headers had 1,757 lines. The Rust host
modules have 1,673 lines and separate command dispatch, project files,
SDK discovery, build tools and packaging. The new host build adds a
Cargo compile, which took about 0.6 seconds in this comparison. Cargo
adds no external crate dependencies to the SDK.
