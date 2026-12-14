# Unreleased

## Logical game resolution

- Added optional fixed logical game resolution and integer or aspect-fit scaling
  for Lua, Rust, and C desktop GLFW hosts. Pointer coordinates can be converted
  from window space to game space. The FPS and stats HUD draws at window scale
  so it stays readable on small game canvases. Virtual resolution honors host
  HiDPI flags and does not enable HiDPI. Android does not support an explicit
  game size. See [window modes](../api/window-modes.md#logical-game-resolution).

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
# Color palettes

- Added color conversion and adjustment operations, plus owned mutable palettes
  with copy, search, clone, and inclusive rotation support in the native, Lua,
  and Rust APIs. See the [color](../api/color.md) and
  [palette](../api/palette.md) references.
