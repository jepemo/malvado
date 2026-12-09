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
backend. Wayland still rejects non-windowed modes. Render FPS and VSync, title
and icon options, and six other startup options discussed for the wider window
work remain pending. This list does not assign a release or close issue #34.
