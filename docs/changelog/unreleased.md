# Unreleased

## Fixed

- A Lua spawn that runs out of memory leaves no process behind. A collider
  assignment that cannot allocate native state reports the error and keeps
  the old collider.

## Changed

- The desktop SDK uses a Rust authoring CLI for C, Lua and Rust projects.
  Existing projects and commands work with the complete new SDK. Building
  the host SDK from source now needs the pinned Rust toolchain. The prebuilt
  SDK creates, checks and runs Lua games without Cargo or rustc.
- The website uses the Process Lab visual identity. The landing page and the
  documentation share one light/dark theme with a Light, Dark and System
  selector that remembers the choice. The landing page shows a process field
  animation. The old warm palette and the landscape illustration are gone.

## Added

- The documentation changelog collects published releases, identifies breaking
  changes and links to the documentation for each SDK where available.
