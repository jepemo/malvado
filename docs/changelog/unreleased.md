# Unreleased

## Changed

- The desktop SDK uses a Rust authoring CLI for C, Lua and Rust projects.
  Existing projects and commands work with the complete new SDK. Building
  the host SDK from source now needs the pinned Rust toolchain. The prebuilt
  SDK creates, checks and runs Lua games without Cargo or rustc.

## Added

- The documentation changelog collects published releases, identifies breaking
  changes and links to the documentation for each SDK where available.
