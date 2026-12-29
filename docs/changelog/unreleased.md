# Unreleased

## Added

- Draw points, triangles, ellipses, polygons, polylines, arcs, sectors and Bezier curves in Lua, C and Rust. Polygons can be concave. A see-through shape has one even color, also where its line crosses itself. See [2D shapes](../api/drawing.md), the [drawing showcase](../../examples/drawing-showcase/README.md) and the [vector asteroids game](../../examples/vector-asteroids/README.md).
- `draw_rect` has a corner `radius` and an outline `thickness`. `draw_circle` has an outline `thickness`. A thick outline is centered on the edge. The defaults draw the same pixels as before.
- The Lua `mv.draw` namespace has every drawing function with a short name, for example `mv.draw.rect`.
- C can draw every shape directly in a frame with `mv_window_draw_*`, now also lines. Rust has the same shapes, now also lines, as `Frame` methods and as process commands.
- Mutable images let a game change pixels while it runs, in Lua, C and Rust. Create, clone, crop, fill and blit images, and read or write single pixels or packed RGBA bytes. Load a PNG for editing with `load_image(path, {mutable = true})`. See [mutable images](../api/images.md#mutable-images) and the [pixel editor example](../../examples/pixel-editor/README.md).
- `image_save(image, path)` writes a PNG to a normal file path. `image_encode(image, "png")` returns the PNG bytes, for example for `storage_write`. C and Rust have the same operations.
- Rust games made with `Game::windowed` can get their window with `Game::window()` or `ProcessContext::window()`. Processes can load images with `load_image` and `load_mutable_image`.

## Improved

- The desktop homepage uses less space between sections, so you can see more of the page before scrolling.
- Lua games can encode and decode JSON and read and write structured saves with the `"json"` format. **Breaking change:** JSON asset reads now preserve null as `JSON_NULL`, keep empty arrays distinct from objects, and reject duplicate keys. Compare nulls explicitly and remove duplicate keys from authored files.

## Breaking changes

- `import_globals()` adds 13 Lua globals that start with `image_`, from `image_create` to `image_save`. It raises an error if your game already defines one of these names. Rename your function, or use the `mv` module without `import_globals()`.
- `import_globals()` also adds `draw_point`, `draw_triangle`, `draw_ellipse`, `draw_polygon`, `draw_polyline`, `draw_arc`, `draw_sector` and `draw_bezier`. It raises an error if your game already defines one of these names. Rename your function, or use the `mv` module without `import_globals()`.
