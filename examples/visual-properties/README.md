# Visual properties

This lesson shows three copies of the same sprite side by side: default alpha,
add, and multiply blending. The non-black background makes each blend visible.
After the first draw, a controller freezes the add-blended actor and changes its
live alpha. Its last draw command remains visible with the updated property.

The shared `tile.png` is the project image lesson asset. It is distributed under
the repository license (Apache-2.0); see the root `LICENSE` file. The asset path
is relative to the script, so the example can run from any working directory:

```sh
malvado examples/visual-properties/main.lua
```

The interactive window runs until closed. The source uses the public process
property API documented in [Process visual properties](../../docs/api/process-visual-properties.md).

Build the C version from the repository root with graphics enabled, then run it
from any working directory:

```sh
cmake -S . -B build -DMALVADO_BUILD_RAYLIB=ON
cmake --build build --target example-visual-properties
repo=$(pwd)
(cd /tmp && "$repo/build/example-visual-properties")
```

Run the Rust version from any working directory with its graphics and assets
features (the image path is based on the crate manifest):

```sh
repo=$(pwd)
MALVADO_SDK_PREFIX="/path/to/installed sdk" cargo run \
  --manifest-path "$repo/bindings/rust/Cargo.toml" -p malvado \
  --features graphics,assets --example visual-properties
```

The three versions match in their visible graphics and process behavior, not in
their implementation or command syntax. They use the same `tile.png`; the add
actor is tinted and partially transparent, and remains visible after it freezes.
Close the window to exit.
