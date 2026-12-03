# Unreleased

## Fixed

- A Lua spawn that runs out of memory leaves no process behind. A collider
  assignment that cannot allocate native state reports the error and keeps
  the old collider.

## Added

- The `world` visual debug layer now draws stored standalone collision world
  obstacles as orange outlines. In C, call the explicit synchronous
  `mv_window_draw_world(ctx, world, projection)` inside an active frame;
  the world is borrowed for that call only, an optional live process
  reference projects and clips the outlines through its camera, and the pass
  stops after 4096 obstacles. The new `mv_collision_world_visit` walks the
  same authoritative world storage the collision queries use. Rust exposes
  `frame.debug_world(&game, &world, projection)` on an active frame guard.
  The managed Lua runner draws the layer automatically: it collects each
  live process's `self.world` at its per-process preparation safe point,
  deduplicates one world pointer, and draws right after the scene pass while
  the borrowed pointers are still alive. Worlds retained by no live process
  are not drawn automatically in Lua; use the explicit C or Rust frame call.

## Changed

- Lua project startup now reads the optional project manifest before loading its
  entry script. It applies project defaults for assets, debug layers, window
  settings, frame pacing, and logging. Explicit game settings and CLI log-level
  overrides take precedence. Nested entry scripts use the project root for
  module lookup.
- `malvado new` creates the manifest with the other required project files.
  If a required write fails, it removes the files created by that attempt.
- Desktop and Android Lua exports include a generated runtime file for the
  selected entry and portable startup defaults. The CLI rejects invalid paths
  and startup values that exceed launcher limits before it publishes an export.
  Exports omit the source manifest.
  macOS app exports use manifest name, version, and ID values unless `--id`
  overrides the ID. Android exports use explicit `--id`, `--title`, and
  `--version-name` values before manifest values. Existing defaults remain in
  effect when the manifest omits a value.
- Lua project and loose-script runs accept `--log-level LEVEL` or
  `--log-level=LEVEL`, including headless runs. The exact lowercase levels set
  the initial context before game code and backend startup; later Lua setters
  can change it. Invalid, empty, missing, or repeated values exit with status 2.
  The option is not persisted in exports. Backend opt-out keeps host logging
  policy while the CLI still sets the context. See the [CLI guide](../development/cli.md)
  and [diagnostics guide](../api/diagnostics.md).
- Lua visual-debug settings now accept `true` for the native `MV_DEBUG_DEFAULT`
  preset (FPS, stats, colliders and world obstacles) and `false` to clear all
  layers. Debug option tables remain partial patches. The C and Rust constants
  use the same preset, while Lua no longer exports C bit-mask constants. The
  installed CLI sends the named preset to its native companion.
- The process renderer can show colliders, graphic bounds, pivots, and process
  IDs and types. The screen-space FPS/stats HUD is a separate pass: managed Lua
  and Rust draw it after scene text and fades, and native hosts can call
  `mv_window_draw_debug_hud` before presentation. FPS shows the last measured
  frame interval and its reciprocal; stats show cumulative ticks and live
  processes, because ticks per second are not measured. These layers are off
  by default in C, Lua, and Rust.
- Raylib backend logs now use the shared runtime diagnostic formatter and a
  process-global threshold configured with `MALVADO_LOG_LEVEL`. Desktop logs go
  to stderr; Android logs go to Logcat. The default threshold is `warn`, and
  embedders can preserve their raylib callback with the `native` setting. An
  explicit Lua runner `mv.set_log_level` also controls backend logs for that
  managed session; C and Rust context setters remain independent. Strict
  thresholds retain raylib startup failure details as errors, and Android
  window-startup warnings remain visible because raylib can ignore EGL failures.
- The landing page adapts its header, hero, code examples and install command to
  narrow screens. The mobile menu and theme control support keyboard use, and
  code copy reports success or failure. The example panels keep their source
  text intact while wrapping long lines.
- On wider screens, the landing code panel fits Hello World and scrolls longer
  examples without moving the page layout. The current landing and installation
  guide use the short command to install the latest stable SDK on macOS and Linux.
- The installed C SDK now provides selective `Malvado::process` and
  `Malvado::process_graphics` targets alongside the self-contained standard
  `Malvado::core`. The graphics profile adds animation and collision, not
  drawing, text, cameras or raylib. Use `core` when one executable needs both
  standard and selective context types; do not link overlapping archives.
  Capability-dependent `MvResult` calls report `MV_INVALID_ARGUMENT` when the
  context lacks that capability.
- The desktop SDK uses a Rust authoring CLI for C, Lua and Rust projects.
  Existing projects and commands work with the complete new SDK. Building
  the host SDK from source now needs the pinned Rust toolchain. The prebuilt
  SDK creates, checks and runs Lua games without Cargo or rustc.
- The website uses the Process Lab visual identity. The landing page and the
  documentation share one light/dark theme with a Light, Dark and System
  selector that remembers the choice. The landing page shows a process field
  animation. The old warm palette and the landscape illustration are gone.

## Added

- Added a runtime diagnostics API guide for current C, Lua, and Rust logging
  and copied statistics. Linked the DBG2–DBG5 proposal and clarified that
  profiling, overlays, inventories, and external tooling are not delivered.
  Rust `ProcessContext` can now log and query the same context diagnostics as
  `Game`, so process callbacks can emit records with native process attribution.
- The documentation changelog collects published releases, identifies breaking
  changes and links to the documentation for each SDK where available.
