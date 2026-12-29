# Drawing showcase

This lesson shows every [immediate 2D shape](../../docs/api/drawing.md) in one
window. The Lua, C and Rust versions draw the same picture. Press Escape or close
the window to exit.

| Row | Shapes |
| --- | --- |
| 1 | Points and lines with three widths, rounded rectangles, an outlined circle and a turned ellipse, triangles |
| 2 | A concave polygon, open and closed polylines, one see-through line that crosses itself, two see-through circles |
| 3 | Arcs in both directions, a filled and an outlined sector, a quadratic and a cubic Bezier curve |

Look at the third and fourth picture in row 2. One command has one layer of
color, also where the line crosses itself. Two commands blend where they overlap.

The process gives all commands again each time it runs.
The example needs a desktop display and uses no asset files.

## Lua

```sh
malvado run examples/drawing-showcase/main.lua
```

## C

Build the C version from the repository root with graphics enabled:

```sh
cmake -S . -B build -DMALVADO_BUILD_RAYLIB=ON
cmake --build build --target example-drawing-showcase
./build/example-drawing-showcase
```

The engine clears old commands for a Lua or Rust process. A C process calls
`mv_process_draw_clear` itself at the start of each step.

## Rust

```sh
MALVADO_SDK_PREFIX="/path/to/installed sdk" cargo run \
  --manifest-path bindings/rust/Cargo.toml -p malvado \
  --features graphics --example drawing-showcase
```
