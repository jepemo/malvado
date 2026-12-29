# Camera navigation and picking

Pan and zoom a world grid, select a point with the pointer, and keep the HUD fixed in screen space. The cyan rectangle is a sprite-sized world object. The yellow marker snaps the selected world position to a 10-unit grid. The example uses no external assets.

## Run

- **Lua:** `malvado run examples/camera-navigation/main.lua`
- **C:** build the `example-c-camera-navigation` target, then run `example-c-camera-navigation`.
- **Rust:** `cargo run --example camera-navigation --features graphics` from `bindings/rust/malvado`, with the Malvado SDK configured as described in the Rust guide.

The C and Rust programs use the standard native SDK. The Lua example uses the normal game runner. All versions start in a 320 × 200 window. They do not configure a fixed virtual resolution.

## Controls

- **Arrow keys:** pan in world units.
- **Z / X:** zoom out / in by powers of two, from 1/16 to 16.
- **Left click:** convert the logical pointer position to world coordinates and move the yellow marker to the nearest 10-unit grid intersection.
- **Escape / close window:** exit.

The HUD stays fixed because its process selects screen space. Camera conversions omit process-local scroll and do not clip to a viewport. These variants use their window dimensions as the game coordinates, so they do not create black bars. In a game with a fixed virtual canvas, `mouse_game_position()` or `window_to_game()` first rejects pointers in black bars; only available logical game coordinates should reach `camera_to_world`. The presentation visual tests cover that behavior separately.

## Camera transform

For camera origin `C`, viewport origin `V`, world point `W`, process-local scroll `S`, and zoom `Z`, process drawing uses `V + (W - C - S) * Z`. Camera-only conversion omits `S`. Viewport and host clips stay in logical screen coordinates.

To anchor zoom at a cursor, convert the cursor to world coordinates before and after changing zoom, then move the camera by their difference. This keeps that world point under the cursor. Explicit camera movement cancels Lua follow under the existing camera contract.
