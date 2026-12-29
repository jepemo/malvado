# Draw 2D shapes

See the [color guide](color.md) for color constructors and conversion
operations, and the [palette guide](palette.md) for palette search and cycling.

World graphics, game UI, and fades use the configured game canvas. The platform
presents it with nearest-neighbor sampling and black bars. The FPS and stats
HUD draws on the window after the canvas. Games cannot create or access this
render target directly.

Process graphs and retained commands also support native process-level
[alpha, tint, and blend properties](process-visual-properties.md).

Use immediate drawing for shapes that a process calculates each time it runs.
Use a [reusable graphic](#process-graphics) when a shape should follow a
process's position, rotation, and scale.

```lua
require("malvado").import_globals()

local Overlay = process(function()
  while not key(KEY_ESCAPE) do
    draw_rect {x = 20, y = 20, width = 100, height = 60, color = BLUE}
    draw_circle {x = 180, y = 50, radius = 30, color = WHITE, filled = false}
    draw_line {x1 = 20, y1 = 90, x2 = 180, y2 = 90, color = YELLOW, thickness = 2}
    frame()
  end
end)
start(function() Overlay() end)
```

Call these functions inside a running process. Each takes one options table
and returns no values. The module has the same functions, for example
`mv.draw_rect(options)`. The `mv.draw` namespace has them with short names, for
example `mv.draw.rect(options)`. It also has `mv.draw.text`, `mv.draw.image`,
`mv.draw.sprite`, and `mv.draw.set_color`. A short name is the same function as
the long name. `import_globals()` does not install `draw` as a global.

| Function | Required fields | Optional fields |
| --- | --- | --- |
| `draw_point` | `x` and `y` are one world pixel. | `color` |
| `draw_line` | `x1`, `y1`, `x2`, and `y2` are the endpoints. | `thickness`, `color` |
| `draw_rect` | `x` and `y` are the top-left corner. `width` and `height` are positive integers. | `radius`, `filled`, `thickness`, `color` |
| `draw_circle` | `x` and `y` are the center. `radius` is a positive integer. | `filled`, `thickness`, `color` |
| `draw_triangle` | `x1`, `y1`, `x2`, `y2`, `x3`, and `y3` are the corners. | `filled`, `thickness`, `color` |
| `draw_ellipse` | `x` and `y` are the center. `radius_x` and `radius_y` are positive integers. | `angle`, `filled`, `thickness`, `color` |
| `draw_polygon` | `points` has 3 to 256 corners. | `filled`, `thickness`, `color` |
| `draw_polyline` | `points` has 2 to 256 points. | `closed`, `thickness`, `color` |
| `draw_arc` | `x` and `y` are the center. `radius` is a positive integer. `start_angle` and `sweep_angle` are in degrees. | `thickness`, `color` |
| `draw_sector` | The same fields as `draw_arc`. | `filled`, `thickness`, `color` |
| `draw_bezier` | `points` has three points (quadratic) or four points (cubic). | `thickness`, `color` |

The optional fields have the same defaults in every function:

- `color` is the current drawing color.
- `filled` is `true`. Use `false` for an outline.
- `thickness` is 1 world pixel. It is the width of a line or an outline. A
  filled shape does not use it, but the function still checks it.
- `radius` of a rectangle is 0, which gives square corners.
- `angle` is 0 and `closed` is `false`.

`points` is a list of tables with integer `x` and `y` fields. The command copies
the points. You can change or reuse the table after the call.

```lua
local mv = require("malvado")

local Shapes = mv.process(function(self)
  local arrow = {{x = 20, y = 40}, {x = 80, y = 40}, {x = 80, y = 20}, {x = 120, y = 50},
    {x = 80, y = 80}, {x = 80, y = 60}, {x = 20, y = 60}}
  while not mv.key(mv.KEY_ESCAPE) do
    mv.draw.polygon {points = arrow, color = mv.colors.ORANGE}
    mv.draw.rect {x = 140, y = 20, width = 80, height = 60, radius = 12, filled = false, thickness = 4}
    mv.draw.sector {x = 270, y = 50, radius = 30, start_angle = -90, sweep_angle = 270, color = mv.colors.GREEN}
    mv.frame()
  end
end)
mv.start(function() Shapes() end)
```

The [drawing showcase](../../examples/drawing-showcase/README.md) draws every
shape. [Vector asteroids](../../examples/vector-asteroids/README.md) is a small
game that uses only these shapes. Both have Lua, C, and Rust versions.

Immediate shapes use integer coordinates in world pixels. The origin is at
the top left, and y increases downwards. A rectangle covers
`[x, x + width)` by `[y, y + height)`. At unit scale the last column is
`x + width - 1` and the last row is `y + height - 1`. Use `filled = false`
to draw just the perimeter. A rectangle one pixel wide or high has no interior.
Circles use the native one-pixel outline when `filled = false`.

Line thickness can be fractional. The stroke is centered on the segment
between the endpoint pixel centers. It has flat ends. Equal endpoints draw a
square centered on that pixel, with sides equal to the thickness.

Coordinates must fit a C `int`. Rectangle far edges and all four circle
bounds must also fit a C `int`. Thickness must be finite and between
`FLT_MIN` and `FLT_MAX / 16`, inclusive. Missing required fields, unknown
options, invalid types and out-of-range values raise a Lua error before the
command is added.

### Outlines and corners

A thick outline is centered on the edge of the shape. Half of it is outside and
half is inside. For example, a rectangle outline with thickness 5 goes 2 pixels
outside the rectangle. Outlines of triangles and polygons, and polylines and
Bezier curves, go through the centers of the pixels that you name.

Corners between two segments are cut flat (a bevel). A rectangle with `radius`
0 keeps square corners. If a line turns back on itself, it has no corner there.

The corner `radius` of a rectangle can be any finite number that is 0 or more.
The function limits it to half of the smaller side.

### Polygons and triangles

A polygon can be convex or concave. The corners can go in either direction. The
polygon closes itself, so do not repeat the first point at the end. Extra points
on a straight edge are valid.

These polygons are invalid, filled or outlined:

- Two points are equal.
- Two edges touch or cross.
- The area is zero.
- The box around the polygon has a side of 2^30 pixels or more.

A triangle follows the same rules, so a flat triangle is invalid. An invalid
shape raises an error. To draw a line that crosses itself, use `draw_polyline`.

### Polylines and curves

`draw_polyline` skips a point that is equal to the point before it. If all points
are equal, it draws a square, like `draw_line`. A closed polyline needs three
points after this step.

Angle 0 points right. A positive angle or sweep is clockwise on the screen.
`sweep_angle` is from -360 to 360. A sweep of 0 is valid and draws nothing. A
sweep of 360 or -360 draws a full circle. An outlined sector includes its two
straight edges, but a full circle has none.

A Bezier curve starts at the first point and ends at the last point. The points
between them pull the curve, but the curve does not go through them.

The engine draws curves as short straight segments. The target error is at most
0.25 pixels, measured at the center of a line or outline. The number of segments
has a limit, so very large curves can be less exact:

- Circles, ellipses, arcs, sectors and round corners use at most 256 segments.
  They keep the target up to a radius of about 3200 pixels.
- A Bezier curve uses at most 128 segments. A very large or sharply bent curve can
  go over the target. For example, a curve with the points (0, 0), (50000, 100000)
  and (100000, 0) has an error of about 3 pixels.

### See-through shapes

One command gives each pixel one layer of color. If a see-through line crosses
itself, the crossing has the same color as the rest of the line. The same is true
for corners. Two commands blend with each other, also when they are equal. The
rule also applies to process `alpha`, `tint`, and `blend`.

To do this, the raylib renderer uses the depth buffer of the window for
see-through strokes. It restores the drawing state after each stroke. This is
important only for a C host that draws its own 3D content in the same frame. Do
not expect depth values from before a stroke to stay in the buffer.

Automated tests checked this on macOS, on Linux arm64 with a software renderer,
and on an Android 14 arm64 emulator. Windows, real phones, Linux with a real GPU,
and drivers with only OpenGL ES 2.0 are not tested.

### Immediate shapes and reusable graphics

These shapes are drawing commands. A process gives them again each time it runs,
and they end with the process. There are no separate drawing objects to move or
delete. The reusable graphics are still only
[rectangles and circles](#process-graphics), because a graphic also gives the
process its collision shape. The new shapes do not create a collider.

## Drawing colors and command lifetime

`set_color(color)` sets the default color for later shape commands. The initial color is opaque white. This setting is shared by
processes. Pass `color` in the options to override it for one command. The
command copies its color, and the override leaves the shared default
unchanged. `draw_text` uses the same explicit color forms and defaults to opaque
white. See [text](text.md).

A process draws its graph first, followed by its commands in call order.
Commands use the process's `z`, camera, region, and scroll. They use the
coordinates you pass to them directly in that view. Each command stays visible
until the process runs again, even at a lower `fps`. Sleeping processes are
hidden. Frozen processes stay visible. Commands are released when the process
ends.

`mv.clear_screen(color)` sets the background for later frames. It validates
all supplied channels and uses only RGB. The background is always opaque.
For example, clearing to `TRANSPARENT` fills the window with opaque black.
Invalid input raises an error and leaves the background unchanged.

In C, call `mv_window_draw_box(x, y, width, height, filled, color)` or
`mv_window_draw_circle(x, y, radius, filled, color)` between `mv_window_begin`
and `mv_window_end`. They use the same geometry, with 1 for filled and 0 for
outlined. The functions return 0 for invalid geometry or no window. These
direct calls draw in call order.

The other shapes have direct functions too: `mv_window_draw_point`, `_line`,
`_rect`, `_circle_styled`, `_triangle`, `_ellipse`, `_polygon`, `_polyline`, `_arc`,
`_sector`, and `_bezier`. They need an active frame. They return 1, or 0 for
invalid values, no active frame, or the headless backend.

```c
static const MvDrawPoint arrow[] = {{20, 40}, {80, 40}, {80, 20}, {120, 50}, {80, 80}, {80, 60}, {20, 60}};
MvColor orange = {255, 165, 0, 255};
mv_window_begin((MvColor){0, 0, 0, 255});
mv_window_draw_polygon(arrow, 7, 1, 1, orange);              /* filled, thickness */
mv_window_draw_rect(140, 20, 80, 60, 12, 0, 4, orange);      /* radius, filled, thickness */
mv_window_draw_arc(270, 50, 30, 0, 270, 4, orange);          /* start, sweep, thickness */
mv_window_end();
```

## Lua colors

All Lua color inputs accept a built-in palette color or one of four table forms.
These four tables specify the same color.

```lua
local rgb = {255, 0, 0}
local rgba = {255, 0, 0, 255}
local named_rgb = {r = 255, g = 0, b = 0}
local named_rgba = {r = 255, g = 0, b = 0, a = 255}
```

Red, green, and blue are required. Alpha defaults to 255. Each channel must be
a Lua integer from 0 to 255. Numeric strings and floating-point values such
as `255.0` raise an error. Unknown fields, missing RGB channels, and tables
that mix named and positional keys also raise an error.

Alpha 0 is fully transparent and 255 is fully opaque for shapes, text, and
fade overlays. The screen background stays opaque.

Custom color tables are mutable. Set a channel before passing the table to
a drawing function.

```lua
local BACKGROUND = {r = 18, g = 22, b = 30}
local SOFT_BLUE = {90, 150, 215}
local fog = {180, 190, 210, 80}
fog[4] = 120
```

### Malvado palette

Use `mv.colors` with the namespaced API.

```lua
local mv = require("malvado")
mv.clear_screen(mv.colors.BLACK)
mv.set_color(mv.colors.RED)
```

Use the same constants as globals after importing them.

```lua
require("malvado").import_globals()
clear_screen(BLACK)
set_color(RED)
```

The constants are read-only native values. Read channels with either
`RED.r` or `RED[1]`. Alpha is available as `RED.a` or `RED[4]`. Assigning
to a channel raises an error. To make a mutable copy, use
`{RED.r, RED.g, RED.b, RED.a}`.

| Name | RGBA |
| --- | --- |
| `BLACK` | 0, 0, 0, 255 |
| `WHITE` | 255, 255, 255, 255 |
| `TRANSPARENT` | 0, 0, 0, 0 |
| `GRAY` | 128, 128, 128, 255 |
| `LIGHT_GRAY` | 211, 211, 211, 255 |
| `DARK_GRAY` | 64, 64, 64, 255 |
| `RED` | 255, 0, 0, 255 |
| `GREEN` | 0, 255, 0, 255 |
| `BLUE` | 0, 0, 255, 255 |
| `YELLOW` | 255, 255, 0, 255 |
| `CYAN` | 0, 255, 255, 255 |
| `MAGENTA` | 255, 0, 255, 255 |
| `ORANGE` | 255, 165, 0, 255 |
| `PURPLE` | 128, 0, 128, 255 |
| `PINK` | 255, 192, 203, 255 |
| `BROWN` | 165, 42, 42, 255 |

## Fade the screen

`mv.fade_off(500)` fades to opaque black over 500 ms. Call `mv.fade_on(500)`
to queue a return to transparent black. Both default to 250 ms. For another
color, call `mv.fade_to {color = mv.colors.BLUE, duration_ms = 500}`.

See [Fade transitions](fades.md) for queue behavior, timing, overlay order,
the C and Rust APIs, and migration from Lua tick durations.

## Process graphics

A process can draw a reusable circle or rectangle on every frame. Create a
descriptor once and put it in `graph`:

```lua
require("malvado").import_globals()
local graphics = require("malvado").graphics
local ball = graphics.circle {radius = 20, color = {80, 190, 255}}
local Ball = process(function(self)
  while not key("escape") do
    self.x = self.x + 1
    frame()
  end
end, {defaults = {graph = ball}})
start(function() Ball({x = 100, y = 100}) end)
```

`mv.graphics.rect {width = w, height = h, color = color, pivot = pivot}`
and `mv.graphics.circle {radius = r, color = color}` return immutable,
shareable descriptors. The dimensions are finite numbers in
`FLT_MIN..FLT_MAX / 16`. Fractional sizes are allowed. Both shapes default
to opaque white. A rectangle defaults to a `"center"` pivot and can use
`"top-left"`. A circle always uses its center. Missing required fields and
invalid dimensions, color, pivot, or option names raise an error. Lua keeps
the descriptor alive while any reference exists, including process defaults.

A graph uses the process `x`, `y`, clockwise `angle` in degrees, and uniform
`size` (default 1). `z` keeps its existing draw-order meaning. The graph is drawn
before that process's immediate draw commands. Sleeping processes are hidden;
frozen processes remain visible. `graph = nil` removes the graphic.
Invalid or out-of-range transform values, non-positive size, or scaled dimensions
outside `FLT_MIN..FLT_MAX / 16` skip the graph for that frame. Process field
assignments otherwise keep their existing rules. Values other than supported graphics or images are ignored by automatic drawing.
See [images](images.md#use-images-and-atlas-sprites-as-process-graphics) for
image and atlas sprite graphics.

Without an explicit collider, a supported graphic also supplies its collision
shape, using the same pivot and transform. See [collision](collision.md).
`import_globals()` installs `rect`, `circle`, `region`, and `scroll` as the
same constructors as `mv.graphics`. The flat module fields `mv.rect` and
`mv.circle` are also available. The geometric collision constructors stay
in `mv.collision`; calling the imported `collision(target)` queries processes.

In C, the raylib platform provides `mv_window_draw_transformed_rect` and
`mv_window_draw_filled_circle` between `mv_window_begin` and `mv_window_end`.
The rectangle takes its pivot in local pixels and rotates clockwise. These
functions draw immediately and do not create colliders. They return 0 for
invalid input or no window, including in the headless backend.

## Window clipping in C

Between `mv_window_begin` and `mv_window_end`, call
`mv_window_clip_begin(x, y, width, height)` to restrict subsequent drawing to
one rectangle in logical window pixels. The rectangle must be nonempty and
fully inside the window. Clips cannot be nested. Invalid arguments or state
return 0 without changing the current clip. `mv_window_clip_end()` restores
unrestricted drawing and returns 1, or 0 if no clip is active. Ending a frame
also clears an active clip. These calls return 0 without a graphics window.
This low-level primitive does not implement scrolling.

## Clip a Lua process to a region

Create a reusable region in logical window pixels and assign it to a process:

```lua
local mv = require("malvado")
local viewport = mv.region {x = 20, y = 20, width = 160, height = 100}
local Actor = mv.process(function(self)
    while true do mv.frame() end
end, {defaults = {region = viewport, graph = mv.graphics.circle {radius = 20}}})
```

`region(options)` takes one table with four required fields. The coordinates
`x` and `y` must be integers in the C `int` range, which includes negative
origins. `width` and `height` must be positive integers up to `INT_MAX`.
Unknown fields raise an error. The returned descriptor is immutable and can
be shared by multiple processes, including in process defaults. Assign it to
`self.region` and set `self.region = nil` to clear it. Invalid assignments
raise an error and preserve the current region.

The region stays in logical screen coordinates when the process moves or
rotates, the camera moves, or local scroll changes. The effective clip is the
intersection of the region, window, and selected camera viewport. An empty
intersection hides that process's drawing.

The region clips the process graph and immediate draw commands, including
text and images. It does not clip persistent `write` text, other processes,
or the screen fade. It does not move objects, change draw order, or affect
collision geometry. Changes take effect at the next render. You can create
and assign descriptors in headless mode.

## Window scrolling in C

Between `mv_window_begin` and `mv_window_end`, call
`mv_window_scroll_begin(x, y)` to translate world drawing by `(-x, -y)`.
Coordinates must be finite and have magnitude at most `FLT_MAX / 16`.
`mv_window_scroll_end()` restores window coordinates. A frame end also
restores the state. Calls return 1 on success or 0 for invalid arguments or
state. Scrolling cannot be nested. If a clip is needed, begin it before the
scroll and end it after the scroll. Invalid calls leave both states unchanged.
These functions return 0 when there is no graphics window. They do not change
process positions or collisions.

## Scroll a Lua process

`scroll(x, y)` creates an immutable, shareable descriptor with an absolute
drawing offset. Assign it to `self.scroll` or include it in process defaults.
On the next render, the renderer subtracts `x` and `y` from the process graph
and immediate draw commands.
Coordinates are finite numbers with magnitude at most `FLT_MAX / 16`; the
descriptor stores them as C floats. Assign a new descriptor to replace the
offset, or set `self.scroll = nil` to reset it. Invalid values raise an error,
including during process creation. Descriptors can be created headlessly.

A process's `region` remains in window coordinates and clips the scrolled
result. Processes without the descriptor, persistent text, the fade, and
other processes are unaffected. Scroll does not change process positions,
collision geometry, scheduling, or `z` order. See [camera projection](cameras.md)
for how local scroll and the selected camera combine.


## Combine a process graphic with immediate shapes

Use the arrow keys to move the ball. The process renders the filled graphic
automatically and adds an outline and a line each time it runs.

```lua
require("malvado").import_globals()

local Player = process(function(self)
  self.graph = circle {radius = 20, color = GREEN}

  while not key(KEY_ESCAPE) do
    if key(KEY_LEFT) then self.x = self.x - 4 end
    if key(KEY_RIGHT) then self.x = self.x + 4 end
    if key(KEY_UP) then self.y = self.y - 4 end
    if key(KEY_DOWN) then self.y = self.y + 4 end

    draw_circle {x = self.x, y = self.y, radius = 24, color = WHITE, filled = false}
    draw_line {x1 = self.x, y1 = self.y, x2 = self.x + 35, y2 = self.y,
      color = YELLOW, thickness = 2}
    frame()
  end
end)

return {
  title = "Drawing Demo",
  width = 800,
  height = 600,
  init = function()
    clear_screen(BLACK)
    Player {x = 400, y = 300}
  end
}
```

## Migrate positional Lua drawing calls

- Replace `draw_box(x1, y1, x2, y2)` with `draw_rect {x = x1, y = y1, width = x2 - x1, height = y2 - y1}`.
- For the former positional `draw_rect`, also specify `filled = false`.
- Replace `draw_fcircle(x, y, radius)` with `draw_circle {x = x, y = y, radius = radius}`. For the former positional `draw_circle`, also specify `filled = false`.
- Move graphic dimensions into the options table. For example, `rect(32, 48, {color = RED})` becomes `rect {width = 32, height = 48, color = RED}` and `circle(20)` becomes `circle {radius = 20}`.

## Native process command collection

C hosts can append `mv_process_draw_box`, `mv_process_draw_circle`,
`mv_process_draw_line`, and `mv_process_draw_text` without a window. The line
takes two integer endpoints, a double thickness, and a color, with the same
bounds and rendering behavior as Lua. Text and colors are copied.

The other shapes are `mv_process_draw_point`, `_rect`, `_circle_styled`,
`_triangle`, `_ellipse`, `_polygon`, `_polyline`, `_arc`, `_sector`, and `_bezier`.
Their rules are the same as in Lua. `mv_process_draw_rect` adds a corner radius and
a thickness to `mv_process_draw_box`. `mv_process_draw_circle_styled` adds a
thickness to `mv_process_draw_circle`. Lists use `MvDrawPoint` and have at most
`MV_DRAW_MAX_POINTS` (256) points. The functions copy the points. An invalid shape
returns `MV_INVALID_ARGUMENT` and adds no command.

`mv_process_draw_text_aligned` also works without a window and accepts an
`MV_TEXT_ALIGN_*` constant. `mv_process_draw_text` uses left alignment.
Use `mv_process_draw_text_font` with a live custom font and size 1..1024.
It retains the font until command cleanup. Its `_owned` variant can also
take a lifetime owner on success, which is released after the native font.
Use
`mv_process_draw_image_region` for retained image regions and transforms.
The `_owned` variant also takes a binding lifetime owner on success. Native
images are released before the owner. Failure preserves the previous list and
caller ownership. Release commands before closing the window.

Commands keep append order and use world coordinates. They do not use the
selected graph's position, angle, scale, or collider. Rectangle far edges and
circle bounds must fit C `int`. Text keeps the immediate built-in renderer behavior:
raylib uses a minimum size of 10 pixels, including for nonpositive values.
`mv_process_draw_count` reports the list length. `mv_process_draw_clear` releases
the list. Clear is idempotent. Kill, return, and context cleanup also release it.
Ticks and signals do not clear commands. A language host must clear immediately
before each actual process activation, after its cadence check.

`mv_window_draw_process_graphics` draws each selected graph, then that process's
commands, in native z/creation order. Sleeping processes are hidden; frozen
processes remain visible. Camera, region, local scroll, and host scopes apply.
An invalid graph transform does not hide independent commands. The pass restores
host scopes and flushes borrowed texture uses before return.
`mv_window_draw_process_commands` draws only one list in the current scopes;
the caller supplies visibility and projection. Both require an active frame.
Collection does not add a scheduler.


## Shared Lua command storage

Lua primitive, immediate text, whole-image and region/sprite commands use the
native list in call order. Lua clears the previous list only before resuming the
coroutine, after its cadence check. Sleeping/frozen and low-cadence processes
keep the existing visibility and persistence rules. The graph draws first.
Image commands also keep Lua image userdata reachable until the next activation
or cleanup. These Lua roots contain no duplicated command fields. Text is copied
by C. Lua inspection reads native command counts, including commands added by C.
Native clear is visible immediately on frozen Lua processes.

## Shared text alignment

`mv_text_aligned_x(x, width, alignment, &out)` in `malvado/graphic.h`
computes the horizontal origin from a measured pixel width. Use 0 for left,
1 for center, or 2 for right. Center subtracts `width / 2` with integer
rounding. The result saturates at `INT_MIN`. A negative width, unknown
alignment, or NULL output returns 0 and leaves the output unchanged.
The operation requires no window, allocation, or process.

Immediate and persistent text use this operation with the same built-in
or custom font measurement. Lua uses `TEXT_ALIGN_LEFT`, `TEXT_ALIGN_CENTER`,
and `TEXT_ALIGN_RIGHT` or the corresponding string values.

Rust exposes the same core operation through
`malvado::graphic::TextAlignment::{Left, Center, Right}`:

```rust
use malvado::graphic::TextAlignment;
assert_eq!(TextAlignment::Center.aligned_x(100, 25)?, 88);
# Ok::<(), malvado::Error>(())
```

Negative widths return `Error::InvalidArgument`. Width measurement remains
explicit. This value helper does not create or retain persistent text objects.
