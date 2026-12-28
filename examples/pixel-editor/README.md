# Pixel editor

This lesson shows how to change the pixels of a [mutable image](../../docs/api/images.md#mutable-images)
while the game runs. You paint on a 32 × 32 canvas that is ten times larger on
the screen. The Lua, C and Rust versions have the same controls and behavior.

| Control | Action | Image operation |
| --- | --- | --- |
| Left mouse button | Paint one orange pixel | Set a pixel |
| C | Clear the canvas | Clone, then clear |
| U | Restore the canvas from before the last clear | Blit with `replace` |
| X | Copy the 8 × 8 area at the pointer to the stamp | Crop |
| Space | Draw the stamp at the pointer | Blit with alpha |
| S | Save the canvas once | Save |
| Escape | Exit | |

At the start, the canvas shows a cyan and white checkerboard in its top-left
corner. This is also the first stamp. The program builds it from one block of RGBA
bytes. X does nothing if the 8 × 8 area does not fit on the canvas.

S writes `pixel-editor.png` in the current working directory. It replaces an
older file with that name. The program prints the result and shows it below the
canvas. The example needs a desktop display and uses no asset files.

## Lua

```sh
malvado run examples/pixel-editor/main.lua
```

## C

Build the C version from the repository root with graphics enabled:

```sh
cmake -S . -B build -DMALVADO_BUILD_RAYLIB=ON
cmake --build build --target example-pixel-editor
./build/example-pixel-editor
```

## Rust

```sh
MALVADO_SDK_PREFIX="/path/to/installed sdk" cargo run \
  --manifest-path bindings/rust/Cargo.toml -p malvado \
  --features graphics --example pixel-editor
```

Rust `Image::clone` shares the pixels. The Rust version uses `deep_copy` for the
backup.
