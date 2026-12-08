# Unreleased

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
