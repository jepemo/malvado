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

Position and restoration state, resize events, display selection, render FPS
and VSync, title and icon options, and HiDPI behavior remain pending. Six other
startup options discussed for the wider window work also remain pending. This
list does not assign a release or close issue #34.
