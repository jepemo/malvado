# Unreleased

## CLI

- Add Lua `malvado run --watch` for syntax-checked whole-game restarts after
  project changes. Invalid Lua keeps the current game running. Watch mode does
  not preserve runtime state and does not support C or Rust projects.
- Add global and command-specific help, including focused macOS app and Android
  export help. Help aliases print to stdout and exit successfully; invalid
  command arguments return a focused usage hint on stderr. Android help lists
  both ways to supply the Rust ABI probe runner.
