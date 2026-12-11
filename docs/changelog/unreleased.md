# Unreleased

## Custom JSON assets

- Added read-only `asset_read(path, "json")` support to Lua for custom game
  data. C and Rust can read the same game-relative asset bytes. This does not
  add a scene format or file-writing API. See the [asset source guide](../api/asset-sources.md#read-game-asset-bytes-and-json).

## Process graphics

- Added native process alpha, RGBA tint, and alpha/add/multiply blend properties
  for C, Lua, and Rust. Lua supports the `self.alpha`, `self.tint`, and
  `self.blend` fields; Rust supports accessors and `SpawnOptions` initialization.
  See the [process visual properties guide](../api/process-visual-properties.md).
  Desktop OpenGL 3.3 pixel fixtures passed; GLES and other profiles remain
  unverified.
- **Breaking changes in Lua and Rust source:** Rename custom Lua process
  fields named `alpha`, `tint`, or `blend` in defaults, spawn options, and
  handle accesses. The `effects` name remains available for custom data.
  In exhaustive Rust `SpawnOptions` literals, set the three new fields or add
  `..SpawnOptions::default()`.
