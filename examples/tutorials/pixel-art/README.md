# Pixel-art canvas

This focused Lua example uses a 320x180 logical canvas, integer scaling,
camera follow, a pointer converted from window coordinates, screen-space text,
and runtime window modes.

From the repository root, run `malvado run examples/tutorials/pixel-art`.
Press the arrow keys to move the player, move the pointer over the canvas to
see its marker, and press 1, 2, or 3 to select windowed, borderless, or
fullscreen mode. A desktop GLFW display is required. Borderless/fullscreen
transitions are not supported on Wayland; use the windowed mode there. The
example uses no external assets.

For a bounded runtime check, run:

```sh
timeout 10 malvado run examples/tutorials/pixel-art
```

The expected result is exit status 124 after the timeout, with the window
visible during the run. Any other non-zero status is a launch or runtime error.

The engine example is tracked by [#153](https://github.com/jepemo/malvado/issues/153).
