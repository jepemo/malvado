# Unreleased

## Process graphics

- Added native process alpha, RGBA tint, and alpha/add/multiply blend properties
  for C, Lua, and Rust. Lua supports the `self.alpha`, `self.tint`, and
  `self.blend` fields; Rust supports accessors and `SpawnOptions` initialization.
  See the [process visual properties guide](../api/process-visual-properties.md).
  Desktop OpenGL 3.3 pixel fixtures passed; GLES and other profiles remain
  unverified.
