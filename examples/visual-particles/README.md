# Process-based particle effects

This lesson uses ordinary processes as particles. Each particle owns its
position and alpha. It fades according to elapsed seconds (`self.delta`), not
according to the number of frames. The shared tile image is from the image
lesson and is licensed under Apache-2.0; see the root `LICENSE` file.

Run from any working directory:

```sh
malvado examples/visual-particles/main.lua
```

The window remains open until closed. See [process visual properties](../../docs/api/process-visual-properties.md)
for the alpha contract.

Run the C version from the repository root after building with graphics enabled:

```sh
cmake -S . -B build -DMALVADO_BUILD_RAYLIB=ON
cmake --build build --target example-visual-particles
./build/example-visual-particles
```

Run the Rust version with its graphics and assets features:

```sh
MALVADO_SDK_PREFIX="/path/to/installed sdk" cargo run \
  --manifest-path bindings/rust/Cargo.toml -p malvado \
  --features graphics,assets --example visual-particles
```

All three versions use the same `tile.png` and emit independent particles from
the center of the window. Close the window to exit.
