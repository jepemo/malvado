# Cameras and scrolling

Follow a player across a world that extends beyond the window. The
player stays near the center while a wall moves across the view and
the instructions stay fixed.

## Run the example

Install the [desktop SDK](../../start/installation/) and download
`main.lua`. Open a terminal in the download directory.

```sh
malvado run main.lua
```

Move with the arrow keys. Watch the wall slide left as the player moves
right. Press Escape or close the window to exit.

<!-- example -->

## Separate the world from the window

The player and wall have coordinates in the world. `camera_follow(self)`
moves the main camera so the player's origin stays in the center of the view.
A process with `self.camera = false` draws in screen space. The instructions
use that setting and a higher `z` to draw over the other processes.

You can set the main camera's world position with `camera_set(x, y)`.
For a smaller view, use `camera_create {viewport = region {x = 40, y = 60,
width = 300, height = 240}}` and assign the camera to the processes it
should show. The viewport is the screen rectangle that clips their drawing.
A process can apply a further clip with `self.region` or an offset with
`self.scroll = scroll(dx, dy)`. Processes across views share z and creation
order. Persistent text draws after them in screen space.

## Convert a point

Subtract the camera position from a world point, multiply by camera zoom, then
add the unscaled viewport origin. Process drawing also subtracts that process's
local scroll. At zoom 1, world (120, 65), camera (100, 50), and viewport origin
(40, 60) give camera screen position (60, 75). A process with scroll (5, 5)
draws at (55, 70).

Use `camera_to_world(x, y)` to map a logical mouse position back to world
coordinates for the main camera, or pass an explicit camera first. Camera
conversion omits process-local scroll and does not clip, so account for scroll
and check the viewport before picking an object. Use `camera_set_zoom(zoom)`
to change the view scale. Changing a process's `size` scales only its own
graphic and collider.

## Playground

<!-- playground -->

The [`camera_set` reference](../../reference/lua/cameras/camera_set/)
covers setting a camera's world position.

## Try a change

Try removing `camera_follow(self)` from the example. The camera stays
at its initial location and the player can walk out of view. Its world
movement works as before.

See the [Lua camera reference](../../reference/lua/cameras/), the
[camera guide for C and Lua](../../concepts/cameras/) and the
[experimental Rust camera guide](../../concepts/rust-camera-animation/).
