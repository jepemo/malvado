# Unreleased

## Added

- Mutable images let a game change pixels while it runs, in Lua, C and Rust. Create, clone, crop, fill and blit images, and read or write single pixels or packed RGBA bytes. Load a PNG for editing with `load_image(path, {mutable = true})`. See [mutable images](../api/images.md#mutable-images) and the [pixel editor example](../../examples/pixel-editor/README.md).
- `image_save(image, path)` writes a PNG to a normal file path. `image_encode(image, "png")` returns the PNG bytes, for example for `storage_write`. C and Rust have the same operations.
- Rust games made with `Game::windowed` can get their window with `Game::window()` or `ProcessContext::window()`. Processes can load images with `load_image` and `load_mutable_image`.

## Improved

- The desktop homepage uses less space between sections, so you can see more of the page before scrolling.
- Lua games can encode and decode JSON and read and write structured saves with the `"json"` format. **Breaking change:** JSON asset reads now preserve null as `JSON_NULL`, keep empty arrays distinct from objects, and reject duplicate keys. Compare nulls explicitly and remove duplicate keys from authored files.

## Breaking changes

- `import_globals()` adds 13 Lua globals that start with `image_`, from `image_create` to `image_save`. It raises an error if your game already defines one of these names. Rename your function, or use the `mv` module without `import_globals()`.
