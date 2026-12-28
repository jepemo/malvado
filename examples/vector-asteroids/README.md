# Vector asteroids

This small game draws everything with [immediate shapes](../../docs/api/drawing.md).
The Lua, C and Rust versions have the same rules and controls.

| Control | Action |
| --- | --- |
| Left and Right | Turn |
| Up | Fly forward |
| Space | Fire |
| Escape | Exit |

A shot splits a large rock into two small ones. Each hit gives one point. You win
when no rocks are left. The game is over when a rock hits the ship.

Each rock, shot and ship is a process. The process keeps its position, angle and
size. The game calculates each corner from these values with the `displacement`
math function. Commands do not turn or scale with the process by themselves.

The shapes have no collider, so each process has its own circle collider.
The example needs a desktop display and uses no asset files.

## Lua

```sh
malvado run examples/vector-asteroids/main.lua
```

## C

Build the C version from the repository root with graphics enabled:

```sh
cmake -S . -B build -DMALVADO_BUILD_RAYLIB=ON
cmake --build build --target example-vector-asteroids
./build/example-vector-asteroids
```

## Rust

```sh
MALVADO_SDK_PREFIX="/path/to/installed sdk" cargo run \
  --manifest-path bindings/rust/Cargo.toml -p malvado \
  --features graphics --example vector-asteroids
```
