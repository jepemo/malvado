# Unreleased

## Highlights

- One desktop CLI handles C, Lua and Rust projects. Lua projects can use an
  optional `malvado.toml` to set startup defaults and export metadata.
- Runtime diagnostics, debug layers, retained text and selective C library
  compositions make it easier to inspect games and build smaller hosts.
- The documentation site now has a responsive Process Lab landing page, shared
  light/dark theme, runnable examples and generated Lua API references.

## Added

- Added optional `malvado.toml` project manifests. Lua startup reads the
  manifest before the entry script; explicit game settings take precedence,
  and `--log-level` overrides the manifest logging level. Nested Lua entries
  resolve modules from the project root. `malvado new` creates the manifest
  with the required project files and removes files from an unsuccessful
  creation attempt.
- Added generated Lua runtime startup data to desktop and Android exports.
  Export validation checks launcher path and startup limits before publishing;
  exports omit the authoring manifest. macOS metadata uses manifest values
  unless CLI values override them. Android CLI `--id`, `--title`, and
  `--version-name` take precedence over manifest metadata.
- Added runtime diagnostics guides and APIs for C, Lua, and Rust logging and
  copied statistics. Rust `ProcessContext` can read diagnostics and log with
  native process attribution. Profiling, resource inventories and
  external integrations remain proposals, not delivered APIs.
- Added the `world` visual debug layer for stored standalone collision-world
  obstacles. C calls `mv_window_draw_world(ctx, world, projection)` inside an
  active frame; Rust calls `frame.debug_world(&game, &world, projection)`. Both
  borrow the world for the call and draw at most 4096 obstacles. Managed Lua
  collects worlds held by live processes, deduplicates pointers, and draws them
  after the scene pass. Unretained worlds are not drawn automatically.
- Added standalone owned C text content, Lua persistent text backed by the
  native registry, and Rust owned text and context text handles. Native retained
  text styles can keep fonts alive and draw entries in creation order. Lua and
  Rust runner text presentation now uses the shared native drawing service.

## Changed

- The desktop SDK authoring CLI is now written in Rust and works with its
  matching installed native `malvado-run` companion. Building the host SDK
  requires the pinned Rust toolchain; using the prebuilt SDK to create, check,
  and run Lua games does not require Cargo or rustc. C-only and cross-compiled
  runtime builds do not require the host CLI.
- Lua project and loose-script runs accept `--log-level LEVEL` and
  `--log-level=LEVEL`, including headless runs. Exact lowercase levels set the
  initial context before game code and backend startup; later Lua setters can
  change it. Invalid, empty, missing or repeated values exit with status 2.
  This run-only option is not persisted in exports. With backend logging set
  to `native`, the host retains its logging policy while the CLI still sets the
  context threshold.
- Lua debug settings accept `true` for the default preset (FPS, stats,
  colliders and world obstacles) and `false` to clear all layers. Option tables
  remain partial patches. C and Rust use the matching preset constant; Lua
  exposes named options, not C bit-mask constants.
- Process rendering can show colliders, graphic bounds, pivots, and process IDs
  and types. Managed Lua and Rust draw FPS/stats after scene text and fades;
  native C hosts can call `mv_window_draw_debug_hud` before presentation. FPS
  reports the last measured frame interval and reciprocal. Stats report
  cumulative ticks and live processes, not ticks per second. These layers are
  off by default.
- Raylib backend logs use the shared diagnostic formatter and a process-global
  threshold configured with `MALVADO_LOG_LEVEL`. Desktop output goes to stderr;
  Android output goes to Logcat. The default is `warn`. Embedders can preserve
  their callback with `native`. Strict thresholds retain raylib startup failure
  details as errors, and Android window-startup warnings remain visible because
  raylib can ignore EGL failures.
  In a managed windowed Lua session, `mv.set_log_level` also updates the
  backend threshold unless the host selected `native`. C and Rust context
  setters leave the backend threshold unchanged.
- The installed C SDK provides selective `Malvado::process` and
  `Malvado::process_graphics` compositions, alongside self-contained
  `Malvado::core`. The graphics profile adds animation and collision, not
  drawing, text, cameras or raylib. Do not link overlapping archives in one
  executable. Capability-dependent `MvResult` calls return
  `MV_INVALID_ARGUMENT` when the context lacks that capability.
- The landing page adapts its header, hero, code examples and install command to
  narrow screens. Keyboard users can operate the menu and theme control; code
  copy reports success or failure. Example panels preserve source text while
  wrapping long lines. The shared landing/docs theme offers Light, Dark and
  System and remembers the selection. The landing page now has Process Lab
  styling and a process-field animation.
- The current landing page and install guide use the short command to install
  the latest stable SDK on macOS and Linux. The landing code panel fits Hello
  World on wide screens and scrolls longer examples without shifting the page.

## Fixed

- A Lua spawn that runs out of memory leaves no process behind. A collider
  assignment that cannot allocate native state reports the error and keeps the
  old collider.

## Upgrade, compatibility and limits

- The compatibility baseline for this milestone is the published v2.1.0 SDK.
  There is no general source migration step for the features above. Changes
  made only between v2.1.0 and this unreleased revision are not described as
  breaks in a published release. Malvado 2.x does not promise C ABI
  compatibility; use the matching headers, libraries, CLI and companion from
  one SDK installation.
- If building the desktop SDK from source, install the pinned Rust toolchain.
  This is a build-time requirement only. Users of the prebuilt SDK do not need
  Cargo or rustc for Lua project creation, checks or runs. Cross-compiled and
  C-only runtime builds remain independent of the host CLI.
- Existing commands remain available through the Rust CLI, but the installed
  CLI and native `malvado-run` companion must come from the same SDK. Do not
  mix binaries from different SDK versions.
- Manifests are optional. For a folder with both Lua and native entry points,
  set `project.language` to select the project; to run only a Lua script,
  pass its path to `malvado run`. Native projects may use metadata and the
  asset directory but reject Lua entry, window, timing, debug and logging
  settings. See the [project manifest reference](../development/project-manifest.md).
- Lua exports omit CLI and manifest diagnostics settings. Set diagnostics in
  game code if the exported player needs them. `MALVADO_LOG_LEVEL` configures
  the raylib backend; it does not initialize C or Rust context logging.
- Automatic world-overlay drawing applies only to managed Lua worlds retained
  by live processes. Use the explicit C or Rust frame call for other worlds.
  World rendering is capped at 4096 obstacles. FPS and tick statistics do not
  provide profiling or per-process timing.
- Selective C archives are alternatives, not additive layers: use `core` when
  one executable needs both standard and selective context types. For desktop
  drawing and raylib, use the standard SDK graphics target.
