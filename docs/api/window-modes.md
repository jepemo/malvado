# Window modes

Lua games can start in a decorated window, a borderless desktop window, or
fullscreen. The public values are `mv.WINDOW_MODE_WINDOWED`,
`mv.WINDOW_MODE_BORDERLESS`, and `mv.WINDOW_MODE_FULLSCREEN`.

```lua
local mv = require("malvado")
return {
  width = 800,
  height = 600,
  window_mode = mv.WINDOW_MODE_FULLSCREEN,
  init = function() end,
}
```

The same initial mode can be set with `[window] mode = "fullscreen"` in
`malvado.toml`. The CLI can override it for one run:

```sh
malvado run --fullscreen
malvado run --watch --windowed
```

The second command starts each watched game instance windowed while retaining
the authored setting for later runs.

Change and read the mode while a graphical Lua game is running:

```lua
mv.set_window_mode(mv.WINDOW_MODE_BORDERLESS)
assert(mv.window_mode() == mv.WINDOW_MODE_BORDERLESS)
```

The equivalent namespaced calls are `mv.window.set_mode(mode)` and
`mv.window.mode()`. The setter returns no values. The getter returns one named
mode constant. Invalid modes raise an error. The window must be live, and a
mode change must occur outside a drawing frame. Headless games cannot use a
non-windowed mode.

Window title and size are also available as `mv.window.set_title(title)`,
`mv.window.size()`, and `mv.window.set_size(width, height)`. Their established
flat aliases remain `mv.set_title`, `mv.set_window_size`, and `mv.window_size`.

## Window controls

The desktop GLFW backend provides placement and window-state requests:

```lua
local x, y = mv.window.position()
mv.window.set_position(x + 24, y + 24)
mv.window.center()
mv.window.maximize()
print(mv.window.state(), mv.window.focused())
mv.window.restore()
mv.window.minimize()
```

Coordinates are signed logical desktop coordinates. Position and state getters
report observed operating-system state. Setters report that the request was
accepted, not that the window manager has completed it. `window.state()` returns
`"normal"`, `"minimized"` or `"maximized"`. `window.focused()` is a boolean.
Position and centering are unsupported on Wayland and for fullscreen windows.
Minimize, maximize, and restore requests are also rejected on Wayland and for
fullscreen windows. On Wayland, `window.state()` can report normal, but the
backend cannot report a minimized or maximized state. The window manager can
reject or delay supported desktop requests. Backends without an operation
report an error instead of silently accepting a no-op.
All requests require the owner thread and must run outside an active render
frame. Focus changes do not pause game processes.

`mv.window.resized()` and the flat `mv.window_resized()` report whether the
logical window size changed since the preceding logical tick. The result is a
non-consuming snapshot, coalesces multiple changes, and is shared by all
processes in that tick. A render frame without a simulation tick does not
consume the event. Catch-up ticks do not replay it. In headless Lua, calls to
`set_window_size` update the virtual size and produce the same tick snapshot.
Headless C window operations and graphical state operations are unsupported.

The default window is resizable. Set `resizable = false` in Lua startup options,
or `[window] resizable = false` in `malvado.toml`, to disable interactive
resizing. Programmatic resizing remains available. The setting is ignored by
headless Lua and is not supported by Android exports.

## Logical game resolution

A game can render at a fixed logical size and scale that image into its window.
For example, set `game_width = 320`, `game_height = 180`, and optionally
`scale_mode = "fit"` in Lua startup options. These direct option keys are
different from the manifest schema, which uses `[game] width`, `height`, and
`scale_mode`. `"integer"` is the default. Use `mv.game_size()` or
`mv.game.size()` for the drawing size. Use `mv.window.size()` or
`mv.window_size()` for the window size in logical units. The drawable
framebuffer is measured separately in physical pixels and can be larger on a
HiDPI display. Scaling and bars are computed in drawable pixels.

`mv.window_to_game(x, y)` and `mv.window.to_game(x, y)` convert explicit
window-relative coordinates into game coordinates. They are the same function.
Each returns two values, or `nil` in the bars or outside the window.
With no configured game resolution, points inside the window are unchanged.
For mouse input, sample the pointer directly to keep its fractional position:

```lua
local pointer_x, pointer_y = mv.input.mouse_game_position()
```

`mouse_game_position()` reads and converts the current pointer in one call. It
returns `nil` when the pointer is in the bars or unavailable. The physical
`mouse_position()` values remain unchanged. Calculate movement by
subtracting successive successfully converted positions from the same
presentation transform; there is no separate scaled mouse-delta API. For
zoom-aware picking, pass successful logical coordinates to `camera_to_world`.
Camera conversion does not repeat presentation scaling and does not accept
points in black bars itself. See [2D cameras](cameras.md). Scaling is
available on desktop GLFW only. Android rejects an explicit game resolution,
including in headless mode.
Malvado does not enable HiDPI when it opens a virtual canvas. It honors HiDPI
flags that a native host sets in raylib before it opens the window.
Wayland does not support window mode transitions. Use windowed mode there.
Each axis is at most 4096 and the canvas has at most 4194304 pixels. Integer
scaling uses aspect-fit below 1×. Aspect-fit rounds down the dimension that
does not reach the drawable edge, with a minimum of one pixel. An odd spare
pixel goes to the right or bottom.

World graphics, game UI, and fades draw on the canvas. The FPS and stats HUD
draws over the presented canvas in native window coordinates. The bars stay
black except where the HUD covers them.

## Support and limits

Non-windowed modes require desktop GLFW. Startup in a non-windowed mode is
unsupported on Wayland and fails before the game starts. Runtime mode changes
are also unsupported on Wayland. The headless backend rejects non-windowed
modes. Android does not support authored non-windowed modes; Android export
rejects them. The default windowed mode remains supported.

When a game enters fullscreen or borderless mode, Malvado selects the connected
monitor with the largest intersection with the window. An already attached
fullscreen monitor takes priority. Equal intersections prefer the previous
window location, then the primary monitor, then GLFW's monitor order.

When a game returns to windowed mode, Malvado restores its saved size and
position when its title bar is still reachable. Otherwise Malvado moves and,
if needed, resizes the window to fit within a connected monitor's work
area. The work area excludes system bars. On macOS, monitor bounds come from
CoreGraphics in logical screen coordinates. Other desktop GLFW platforms use
GLFW monitor positions and mode dimensions. Fullscreen requests continue to
use the selected monitor's GLFW video mode; borderless windows use its logical
screen bounds.

Monitor selection and safe restoration are supported by the desktop GLFW
backend. Wayland still rejects non-windowed modes and desktop placement
requests. State controls depend on the platform window manager.
