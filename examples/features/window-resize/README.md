# Runtime window resize

Resize an open window and read its dimensions in logical pixels. To try
switching between windowed, borderless, and fullscreen modes in Lua, see the
[release smoke project](../../release-smoke/README.md).

[C](c/main.c) · [Lua](lua/main.lua) · [Rust](rust/main.rs)

Use the [shared SDK setup](../README.md#prepare-a-project) with
`examples/features/window-resize` as the lesson source. Use a graphical
desktop GLFW build and a display. Enter the generated project and run:

```sh
cd lesson
malvado run
# Or force a windowed start, including when using the watcher:
malvado run --watch --windowed
```

The window opens at 320 × 240. The program reads focus and state, requests a
desktop position and centering where supported, then requests maximize and
restore. It requests 640 × 360 and prints the effective size and resize event.
Each version runs a bounded window exercise and exits. The Lua observer also
stops when the resize process ends, including when a resize request is not
available. The window system can constrain or defer a request. Position and
centering are not available on Wayland. State controls depend on the desktop
window manager.

There are no assets. The sources use the project
[Apache 2.0 license](../../../LICENSE).
