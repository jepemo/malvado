# Unreleased

## CLI

- Add global and command-specific help, including focused macOS app and Android
  export help. Help aliases print to stdout and exit successfully; invalid
  command arguments return a focused usage hint on stderr. Android help lists
  both ways to supply the Rust ABI probe runner.
