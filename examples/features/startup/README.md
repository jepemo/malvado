# Startup

Read the game version from the project manifest, print `ready` once, and exit.
The C and Rust versions create a game context. Lua reads the version before
the bundled runner calls the game table's `init` function.

[C](c/main.c) · [Lua](lua/main.lua) · [Rust](rust/main.rs)

Run the aligned lesson through the [shared SDK setup](../README.md#prepare-a-project),
using `examples/features/startup` as its source. Set `version` in the
project's `malvado.toml` (keep the other settings from `malvado new`):

```toml
[project]
version = "0.1.0-rc.1"
```

Then run `malvado run --headless .` from that directory. For the aligned C and
Rust lessons, run `malvado run` as described in the shared setup.

All versions print `game version: 0.1.0-rc.1` and then `ready` without opening a
window. Without a project version, they print `game version: (none)` instead.
There are no controls or assets. The sources use the project
[Apache 2.0 license](../../../LICENSE).
