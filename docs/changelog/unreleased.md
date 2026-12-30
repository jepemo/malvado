# Unreleased

## Added

- Desktop windows can be positioned, centered, minimized, maximized, restored, and queried for observed state and focus in C, Lua, and Rust. `window_resized()` reports coalesced logical-size changes once per simulation tick, including Lua headless virtual resizing. Lua startup and `[window].resizable` configure user resizing; see [window controls](../api/window-modes.md#window-controls).
- C, Lua, and Rust cameras support uniform zoom from 1/1024 through 1024 and bidirectional world/logical-screen conversion. Zoom scales world graphics and process commands while viewport clips and screen-space UI stay fixed. Follow centers using the visible world extent. Lua adds `camera_set_zoom`, `camera_zoom`, `camera_to_world`, `camera_to_screen`, the `mv.camera` namespace, and matching camera methods. See [2D cameras](../api/cameras.md) and the aligned [camera navigation example](../../examples/camera-navigation/README.md).
- Draw points, triangles, ellipses, polygons, polylines, arcs, sectors and Bezier curves in Lua, C and Rust. Polygons can be concave. A see-through shape has one even color, also where its line crosses itself. See [2D shapes](../api/drawing.md), the [drawing showcase](../../examples/drawing-showcase/README.md) and the [vector asteroids game](../../examples/vector-asteroids/README.md).
- `draw_rect` has a corner `radius` and an outline `thickness`. `draw_circle` has an outline `thickness`. A thick outline is centered on the edge. The defaults draw the same pixels as before.
- The Lua `mv.draw` namespace has every drawing function with a short name, for example `mv.draw.rect`.
- C can draw every shape directly in a frame with `mv_window_draw_*`, now also lines. Rust has the same shapes, now also lines, as `Frame` methods and as process commands.
- Mutable images let a game change pixels while it runs, in Lua, C and Rust. Create, clone, crop, fill and blit images, and read or write single pixels or packed RGBA bytes. Load a PNG for editing with `load_image(path, {mutable = true})`. See [mutable images](../api/images.md#mutable-images) and the [pixel editor example](../../examples/pixel-editor/README.md).
- `image_save(image, path)` writes a PNG to a normal file path. `image_encode(image, "png")` returns the PNG bytes, for example for `storage_write`. C and Rust have the same operations.
- Rust games made with `Game::windowed` can get their window with `Game::window()` or `ProcessContext::window()`. Processes can load images with `load_image` and `load_mutable_image`.

## Changed

- Lua games now run on Lua 5.5.1 instead of Lua 5.4.8, on every platform. The Malvado API and the CLI commands stay the same. Most games need no change. See [Upgrade from 2.5.0](#upgrade-from-250).
- Lua prints warnings on standard error, for example when a finalizer (`__gc`) fails or a script calls `warn()`. Lua 5.4 hid them. Call `warn("@off")` to hide them.
- Lua 5.5 waits longer before it collects unused memory. A game that creates many tables can have a higher memory peak. See the [measurements](../../tools/benchmarks/README.md#table-heavy-lua-workload). Call `collectgarbage("param", "pause", 200)` to collect as often as Lua 5.4 did by default.

## Improved

- The C pixel editor clears its old drawing commands before each step. Repeated steps no longer accumulate duplicate canvas and status commands.
- The desktop homepage uses less space between sections, so you can see more of the page before scrolling.
- The homepage introduces Malvado as a process-oriented game engine and explains how game objects can run as independent processes.
- Lua games can encode and decode JSON and read and write structured saves with the `"json"` format. **Breaking change:** JSON asset reads now preserve null as `JSON_NULL`, keep empty arrays distinct from objects, and reject duplicate keys. Compare nulls explicitly and remove duplicate keys from authored files.

## Breaking changes

- Rust `GameOptions` adds `resizable`. Add `resizable: true` to exhaustive struct literals to keep the previous behavior, or use `..Default::default()`. Set it to `false` to disable user resizing on supported desktops.

- `MvCamera` appends a `double zoom` field, and `MvImageTransform` uses double-precision x/y positions. Native ABI 4 replaces ABI 2, the last released ABI. The intermediate ABI 3 was used only during development of these unreleased changes. Rebuild C and Rust applications and native SDK consumers with the new headers and libraries. `mv_camera_init` and new registry cameras use zoom 1. Recompiled zero-initialized camera aggregates treat the new zero field as legacy zoom 1; the checked setter rejects explicit zero. Rust `malvado-sys` checks the new layouts and ABI before use.
- `import_globals()` adds `camera_set_zoom`, `camera_zoom`, `camera_to_world`, and `camera_to_screen`. It raises an error if your game already defines one of these names. Use the `mv` module or rename conflicting functions.
- `import_globals()` adds 13 Lua globals that start with `image_`, from `image_create` to `image_save`. It raises an error if your game already defines one of these names. Rename your function, or use the `mv` module without `import_globals()`.
- `import_globals()` also adds `draw_point`, `draw_triangle`, `draw_ellipse`, `draw_polygon`, `draw_polyline`, `draw_arc`, `draw_sector` and `draw_bezier`. It raises an error if your game already defines one of these names. Rename your function, or use the `mv` module without `import_globals()`.
- Lua 5.5 changes some Lua behavior. This affects Lua games only:
  - A `for` loop variable is read-only. A script that assigns to it does not load.
  - `print` and `tostring` show enough digits to read back the same number. `0.1 + 0.2` prints `0.30000000000000004`, not `0.3`.
  - `#` can give a different result for a table with `nil` values. `#{nil, nil, 3}` was `3` and is now `0`. Lua never guaranteed this result.
  - An error with a `nil` value becomes the text `<no error object>`.
  - `collectgarbage("setpause", n)` and `collectgarbage("setstepmul", n)` raise an error. The `"incremental"` and `"generational"` options ignore extra arguments.
  - `utf8.offset` returns two values, the start and the end of the character.
  - The default folders in `package.path` and `package.cpath` end in `5.5`, not `5.4`.
  - Bytecode and native C modules made for Lua 5.4 do not work. Lua does not promise binary compatibility between versions.

## Upgrade from 2.5.0

Run `malvado check` on your Lua project first. It finds assignments to loop
variables. Then do the steps that apply to your game:

1. Copy a loop variable to a local before you change it:

   ```lua
   -- Before
   for i = 1, 3 do i = i * 2; print(i) end
   -- After
   for i = 1, 3 do local n = i * 2; print(n) end
   ```

2. Format the numbers that you show to the player, for example
   `string.format("%.2f", value)`. Use `"%.14g"` to round like Lua 5.4.
3. Use `table.pack(...).n` or `select("#", ...)` instead of `#` to count values
   that can be `nil`.
4. Replace `collectgarbage("setpause", n)` with
   `collectgarbage("param", "pause", n)`. Replace
   `collectgarbage("setstepmul", n)` with
   `collectgarbage("param", "stepmul", n)`. Measure your game again, because the
   meaning of the step value changed.
5. Compile bytecode again with Lua 5.5. Build native C modules again with the
   Lua 5.5 headers.
6. Move Lua modules from a shared `5.4` folder to the `5.5` folder, for example
   from `/usr/local/share/lua/5.4` to `/usr/local/share/lua/5.5`. Modules inside
   your game folder stay where they are.
7. Set `"runtime.version"` to `"Lua 5.5"` in the `.luarc.json` file of your
   project. This needs Lua Language Server 3.16.0 or later.
8. Rename variables and functions that are called `global`. The name still works
   in Malvado, but Lua 5.5 reserves it.
9. Rebuild C and Rust native applications against ABI 4. Replace old installed
   headers and libraries together. Existing `mv_camera_init`/`Camera::new` calls
   keep their signatures and select zoom 1. Recompiled zero-initialized
   `MvCamera` aggregates also mean zoom 1; use `mv_camera_set_zoom` or
   `Camera::set_zoom` for an explicit checked value.
