# Unreleased

## Managed project identity

- Expose optional project name, version and ID to Lua, C and Rust games. Lua
  returns a fresh table before startup; native constructors copy identity and
  query strings remain owned by the context. Managed launches use the manifest
  snapshot, while standalone executables do not discover manifests or infer
  Cargo/engine metadata. Document UTF-8 validation, size limits, export
  overrides and watch snapshot behavior in the canonical manifest reference.

## Desktop window modes

- Document Lua window startup modes in `malvado.toml`, game table options, and
  `malvado run --windowed`, `--borderless`, and `--fullscreen` overrides. Lua
  games can also read and change the mode with `mv.window_mode()` and
  `mv.set_window_mode(mode)`, or the `mv.window` namespace. Support is observed
  in the desktop GLFW implementation only; other platform behavior is
  unverified. This documentation does not assign a release or close issue #34.

## Gameplay math and movement

- Document the shared checked 2D math and process movement operations for C,
  Lua, and experimental Rust. Lua now documents both namespace and global
  forms plus process-handle methods. These operations do not apply elapsed-time
  scaling or collision response; use process delta and `world_move` explicitly
  when the game needs them. Update Space Asteroids to use turn, displacement,
  advance, and wrap while keeping its per-tick speeds and firing behavior.
- Preserve exact interpolation endpoints, wrap large values without losing the
  range offset, and turn in the correct direction near a half-turn. Lua methods
  always use their receiver. Movement and point queries reject nonnumeric
  overrides of the process coordinates or angles they use.
- Record the delivered subset and historical exclusions in the compatibility
  and roadmap references. No release is assigned by this documentation work.

## CLI

- Pass command-line arguments to Lua games with `malvado run ... -- GAME_ARGS...`
  and read them with `mv.get_args()` or the imported `get_args` global. The
  first exact separator marks the boundary; watch restarts reuse the initial
  arguments. Desktop Lua launchers also pass ordinary arguments to games.
- Add Lua `malvado run --watch` for syntax-checked whole-game restarts after
  changes to project files, including FPG graphics libraries. Validation errors
  keep the current game running. Watch mode does not preserve runtime state or
  hot-reload code, and does not support C or Rust projects. Closing the game
  window leaves the watcher idle; press Ctrl+C
  in the terminal to stop it. A successful syntax check does not confirm game
  initialization. The five-second syntax-check deadline and future E0.1 window
  workflow are described in the CLI reference and live-editing roadmap.
- Add global and command-specific help, including focused macOS app and Android
  export help. Help aliases print to stdout and exit successfully; invalid
  command arguments return a focused usage hint on stderr. Android help lists
  both ways to supply the Rust ABI probe runner.
