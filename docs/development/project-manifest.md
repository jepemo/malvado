# Project manifest

`malvado.toml` is the optional project manifest. The installed authoring CLI
reads it from the project root. It selects a language and Lua entry point,
sets startup defaults, and supplies metadata to supported exports. The manifest
is not a runtime API and is not copied into exports.

## Example

```toml
schema_version = 1

[project]
name = "Asteroids"
version = "1.2.0"
id = "org.example.asteroids"
language = "lua"
entry = "game/start.lua"

[game]
process_fps = 60
width = 320
height = 180
scale_mode = "integer"

[window]
title = "Asteroids"
width = 800
height = 600
mode = "windowed"

[assets]
directory = "assets"

[debug]
enabled = true
fps = true

[logging]
level = "info"
```

Save `game/start.lua` and an `assets/` directory next to `malvado.toml`, then
run `malvado run .`. All paths below are relative to that root.

## Fields and validation

Unknown keys are errors. Values must have the stated TOML type. All sections
and fields are optional. If present, `schema_version` must be the integer `1`.

| Field | Type and validation | Language applicability and effect |
| --- | --- | --- |
| `schema_version` | Integer; if set, exactly `1`. | All. Selects manifest format. |
| `project.name`, `project.version`, `project.id` | Optional non-empty strings, each at most 4096 UTF-8 bytes, without Unicode control characters. | All. Supplies immutable runtime game identity and export metadata where supported; `id` is also the Android package ID input. |
| `project.language` | `"lua"`, `"c"`, or `"rust"`. | All. Explicitly selects project kind, resolving otherwise ambiguous discovery. |
| `project.entry` | Portable UTF-8 relative path to an existing `.lua` file, at most 4095 bytes (1023 for Android export). No absolute path, empty, `.` or `..` components, hidden, `build`, `dist`, control characters, backslashes, Windows-invalid names, or symlink components. Spaces are allowed. | Lua only. Rejected for C and Rust. |
| `game.process_fps` | Integer from 0 through 60. | Lua only. Initial process timing default. |
| `game.width`, `game.height` | Both must be present; positive integers, each at most 4096, with a product no greater than 4194304. | Lua only. Sets the logical game resolution independently of the physical window size. |
| `game.scale_mode` | `integer` or `fit`; defaults to `integer`. Requires both game dimensions. | Lua only. Selects integer scaling or aspect-fit scaling on desktop GLFW. |
| `window.title` | Non-empty string without control characters. | Lua only. |
| `window.width`, `window.height` | Positive integers no greater than the C `int` maximum. | Lua only. |
| `window.mode` | One of `windowed`, `borderless`, or `fullscreen`. | Lua only. Sets initial window mode; see [window modes](../api/window-modes.md) for backend limits. |
| `window.resizable` | Boolean. Defaults to `true`. | Lua desktop games and supported desktop exports. `false` disables interactive resizing; it does not disable programmatic resize requests. |
| `assets.directory` | Existing directory at the project root; portable UTF-8 relative path of at most 4094 bytes, with no empty, `.` or `..`, hidden, `build`, `dist`, control-character, backslash, Windows-invalid, or symlink components. Spaces are allowed. | Lua, C, Rust. Sets initial asset directory. |
| `debug.enabled` | Boolean. | Lua only. `true` selects the default debug preset; `false` clears layers unless individually overridden. |
| `debug.fps`, `debug.stats`, `debug.colliders`, `debug.world`, `debug.bounds`, `debug.pivots`, `debug.process_ids` | Boolean each. | Lua only. Partial layer settings. |
| `logging.level` | One of `trace`, `debug`, `info`, `warn`, `error`, `off`. | Lua CLI runs only. Native projects reject it. |

Persistent storage has [stricter identity rules](../api/storage.md#identity-and-root)
than general project metadata. A managed startup context uses a portable `project.id`
for its default storage service. If that default cannot be resolved, startup
continues and storage remains unavailable; an explicit host or Lua startup
configuration can provide storage. If the ID is absent or not portable,
context storage is unavailable. See [persistent storage](../api/storage.md).
The CLI currently has no storage-directory override option.

An explicitly selected language must have its usual project files: Lua needs an
entry or Lua sources; C needs `main.c` and `CMakeLists.txt`; Rust needs
`Cargo.toml`. Lua-only startup settings are invalid on native projects rather
than silently ignored.

Game resolution uses an RGBA8 render target; its nominal color storage is
`width * height * 4` bytes (225 KiB at 320x180), plus depth storage and a
composition blit. This is an analytical estimate, not a runtime benchmark.
Android explicitly rejects this request. See [#153](https://github.com/jepemo/malvado/issues/153).

## Discovery and command scope

The CLI recognizes `malvado.toml` in a project directory for `run`, `check`,
`build`, `export` and `doctor`. Without `project.language`, it uses ordinary
project detection. A manifest entry or Lua sources alongside a native entry
can be ambiguous; set `project.language` explicitly. A directory run uses
`project.entry` when present. `malvado run path/to/script.lua` runs that
explicit script; if its parent has a manifest, that manifest is validated and
provides startup defaults, but its selected entry does not replace the script
argument. The explicit script form cannot run a native project.

The direct native Lua runner also accepts its private project-root and startup
packet arguments for packaged launchers. These are implementation details, not
public CLI options. `doctor` checks and reports project/SDK conditions; it
does not launch the game or apply its startup settings. `watch` does not
currently exist as a project command and has no manifest behavior.

## Lua startup precedence

The manifest is read before the selected script runs. Manifest values provide
initial defaults. Values explicitly set by game code take precedence. CLI
`--log-level` overrides `logging.level`; a later Lua log-level setter can then
change the context. Window and process-timing setters in game code can likewise
change the initial values. Relative Lua module lookup uses the project root,
including when the selected entry is in a subdirectory.

## Assets and export metadata

Native C and Rust code can read project identity with `mv_game_info`;
`malvado.game_info()` returns it as a new Lua table before startup. Missing
fields are omitted. An authored `malvado.toml` value is metadata, not a package
override: explicit platform export options such as Android `--id`, `--title`,
and `--version-name` take precedence for package settings. Managed default
constructors receive the discovered metadata. Constructors that take an
explicit `MvGameInfo` use that value (including NULL fields) instead of
discovery.

Each supplied identity field must be valid UTF-8, non-empty, no more than 4096
bytes, and contain no Unicode control characters (U+0000–U+001F and
U+007F–U+009F). The combined hex-encoded identity fits within 16384 bytes.
Standalone games without a manifest receive no identity. A native executable
run directly does not search for a manifest and does not fall back to Cargo or
engine metadata; the managed CLI supplies the project snapshot. A `watch` run
uses the metadata snapshot resolved for that launch; changes require a restart.

`assets.directory` is relative to the project root. For native C and Rust
launches it sets the initial asset directory; code may replace it. Resetting
the directory returns to the game directory, not the manifest directory.
Lua startup receives the directory as an initial setting.

Desktop and Android exports include generated private runtime data for a Lua
entry and portable startup settings, or a native asset-directory sidecar.
Exports omit `malvado.toml`; packaged games do not need the authoring manifest.
The generated startup data also omits the manifest's `debug` and `logging`
sections. Game code can still configure diagnostics in an exported player.
The Lua entry and asset directory must be included by the export's file rules.
Launcher metadata is bounded before export: UTF-8 text fields are at most 4096
bytes, and the complete generated startup packet is at most 16384 bytes. Android
also limits every packaged path to 1023 UTF-8 bytes. Hidden files and directories,
`build` and `dist` directories, and Rust `target` directories are excluded;
symbolic links and unsupported file names are rejected. Export paths use `/`
on every host and reject Windows-reserved names so the same project remains
portable.
macOS app exports use project name/version/ID where applicable, with explicit
CLI ID taking precedence. Android explicit `--id`, `--title`, and
`--version-name` take precedence over manifest metadata. Missing values retain
the existing platform defaults. C and Rust exports do not consume Lua startup
fields.

## Diagnostics

Manifest parse and validation errors are reported when the CLI resolves the
project, before it launches the game. Lua game diagnostics remain runtime
diagnostics and are produced during execution. Export metadata or file-copy
errors occur during export, independently of runtime diagnostics. The manifest
does not configure diagnostic counters or profiling.
