# Pixel-art canvas

Draw a world and a pointer marker on a 320×180 game canvas. The window scales
the canvas without changing its drawing coordinates.

From the repository root, run `malvado run examples/tutorials/pixel-art`.
Use a desktop GLFW display. The example uses no external assets.

1. Press the arrow keys. The camera keeps the player centered as the colored rectangles move past it.
2. Move the pointer across the canvas. The red marker follows it without moving with the camera.
3. Resize the window to show black bars. Move the pointer into a bar. The marker disappears.
4. Press 2 for borderless mode, 3 for fullscreen mode, and 1 to return to windowed mode.
5. Close the window to stop.

On Wayland, stay in windowed mode. Do not press 2 or 3.

The initializer spawns all three processes. The scene redraws its rectangles
on each activation because the engine clears its previous drawing commands.
The UI sets `camera = false` to draw in game coordinates. It rounds the
pointer down only when it passes the position to `draw_circle`.
