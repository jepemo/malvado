# Palette Cycling

This scene draws a fixed small matrix of palette indexes with rectangles. It
rotates only the inclusive zero-based range 1 through 7 every 0.15 seconds.
Index 0 and index 8 remain fixed, so the rotation boundary is visible.

Run from the repository root after building the CLI:

```sh
./build/malvado run examples/palette-cycling/main.lua
```

Controls: Left reverses the rotation; Right moves it forward; Escape exits.
Expect the middle seven palette colors to cycle while both end colors remain
unchanged. The cadence uses elapsed frame time, not a count of rendered frames.
The example needs a display or virtual display and no assets. It is a standalone
Lua lesson, not an aligned catalog entry. See [the palette reference](../../docs/api/palette.md)
for the corresponding C and Rust API snippets.
