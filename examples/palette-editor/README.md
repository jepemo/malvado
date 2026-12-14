# Palette Editor

Edit one entry in a four-color palette and compare it with an independent
clone. The top swatches are live entries; the lower row is the clone. Labels
show Lua's one-based array positions alongside the palette's zero-based API
indexes. The scene also displays a nearest-color search result.

Run from the repository root after building the CLI:

```sh
./build/malvado run examples/palette-editor/main.lua
```

Controls: Left/Right selects an entry; R/G/B/W changes it to that color; C
copies the selected color to the next entry; Escape exits. Editing does not
change the clone. The window needs a display or virtual display and no assets.
This is a standalone Lua lesson, not an aligned catalog entry. See the C and
Rust examples in [the palette reference](../../docs/api/palette.md) for API
parity.
