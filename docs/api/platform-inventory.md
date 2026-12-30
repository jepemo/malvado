# Graphics and platform API inventory

This map covers the delivered window, drawing, image, font, fade, storage, and platform
clock APIs. Input and audio are mapped separately in the [input](input-inventory.md)
and [audio](audio-inventory.md) inventories. The [drawing](drawing.md),
[images](images.md), [Lua process](lua-processes.md), and [C](c-contract.md)
guides define contracts, ownership, errors, and examples. This is a map of
existing APIs, not a selection of additional 2.0 features.

| Area | C | Lua | Evidence |
| --- | --- | --- | --- |
| Native resource adoption | `mv_resource_adopt_image`, `mv_resource_adopt_font`, `mv_resource_adopt_sound`, `mv_resource_adopt_music` | Managed image/font/sound/music loads and sound clones | `platform_resource_adoption`, Rust `managed_platform`, installed signatures |
| Drawing defaults | `mv_draw_state_init`, `mv_draw_state_color`, `mv_draw_state_background` | `mv.set_color`, `mv.clear_screen` | `draw_state`, `lua_primitives`, `visual_draw_order` |
| Window | `mv_window_open`, `mv_window_open_options`, `mv_window_open_options_resizable`, `mv_window_open_game`, `mv_window_open_game_resizable`, `mv_window_set_mode`, `mv_window_mode`, `mv_window_set_position`, `mv_window_position`, `mv_window_center`, `mv_window_minimize`, `mv_window_maximize`, `mv_window_restore`, `mv_window_state`, `mv_window_focused`, `mv_window_resized`, `mv_window_close`, `mv_window_should_close`, `mv_window_set_title`, `mv_window_set_size`, `mv_window_size`, `mv_game_size`, `mv_window_to_game`, `mv_mouse_game_position` | `mv.start` or returned game table; `mv.window` operations and flat position/state/resize calls; `mv.game_size` / `mv.game.size`, `mv.window_to_game` / `mv.window.to_game`, `mv.mouse_game_position` and `mv.input.mouse_game_position`, `mv.SCALE_INTEGER`, `mv.SCALE_FIT` | `lua_start_options`, `presentation_geometry`, `presentation_headless`, `presentation_visual`, Rust `window` |
| Frame and primitives | `mv_window_begin`, `mv_window_end`, `mv_window_flush`, `mv_window_draw_box`, `mv_window_draw_circle`, `mv_window_draw_point`, `mv_window_draw_line`, `mv_window_draw_rect`, `mv_window_draw_circle_styled`, `mv_window_draw_triangle`, `mv_window_draw_ellipse`, `mv_window_draw_polygon`, `mv_window_draw_polyline`, `mv_window_draw_arc`, `mv_window_draw_sector`, `mv_window_draw_bezier`, `mv_window_draw_transformed_rect`, `mv_window_draw_filled_circle`, `mv_window_draw_graphic`, `mv_window_draw_process_graphics`, `mv_window_draw_debug_hud`, `mv_window_draw_process_commands` | `mv.clear_screen`, `mv.set_color`, `mv.draw_rect`, `mv.draw_circle`, `mv.draw_line`, `mv.draw_point`, `mv.draw_triangle`, `mv.draw_ellipse`, `mv.draw_polygon`, `mv.draw_polyline`, `mv.draw_arc`, `mv.draw_sector`, `mv.draw_bezier` and their `mv.draw.*` names, `mv.graphics.rect`, `mv.graphics.circle` | `draw_geometry`, `lua_primitives`, `visual_vector_drawing`, `visual_graphics_process`, `visual_native_lua_commands` |
| World debug overlay | `mv_window_draw_world` | Managed runner draws each live process's `self.world` obstacles; Rust wraps the frame call | `visual_process_graphics_draw`, `visual_native_lua_world_debug` |
| Clipping and scroll | `mv_window_clip_begin`, `mv_window_clip_end`, `mv_window_scroll_begin`, `mv_window_scroll_end` | `mv.graphics.region`, `mv.graphics.scroll`, process `region` and `scroll` | `lua_graphics_process`, `visual_process_region`, `visual_process_scroll`, `visual_window_clip`, `visual_window_scroll` |
| Images | `mv_image_load`, `mv_image_load_for_game`, `mv_image_from_rgba`, `mv_image_from_png`, `mv_image_from_indexed_png`, `mv_image_create`, `mv_image_mutable_from_png`, `mv_image_clone`, `mv_image_crop`, `mv_image_is_mutable`, `mv_image_get_pixel`, `mv_image_set_pixel`, `mv_image_clear`, `mv_image_fill`, `mv_image_get_pixels`, `mv_image_set_pixels`, `mv_image_blit`, `mv_image_encode`, `mv_image_bytes_free`, `mv_image_save`, `mv_image_destroy`, `mv_image_retain`, `mv_process_image_set`, `mv_process_image_animation_set`, `mv_process_image_animation_bind_owned`, `mv_process_image_animation_set_owned`, `mv_process_image_set_owned`, `mv_process_image_get`, `mv_process_image_palette_set`, `mv_process_image_palette_get`, `mv_image_width`, `mv_image_height`, `mv_image_draw`, `mv_image_region_valid`, `mv_image_draw_region`, `mv_process_draw_image_region`, `mv_process_draw_image_region_owned` | `mv.load_image`, `mv.load_indexed_image`, `mv.image_size`, the [mutable image](images.md#mutable-images) functions `mv.image_*` and `mv.image.*`, `mv.draw_image`, `mv.draw_sprite`, process `palette` override; managed image | `image_headless`, `pixel_ops_core`, `visual_image_mutable`, `visual_lua_image_mutable`, `visual_image_rgba`, `visual_image`, `visual_resource_lifetime` |
| Fonts and text | `mv_process_draw_text_font`, `mv_process_draw_text_font_owned`, `mv_window_draw_text`, `mv_window_text_width`, `mv_window_text_height`, `mv_font_load`, `mv_font_load_for_game`, `mv_font_load_codepoints`, `mv_font_load_codepoints_for_game`, `mv_font_destroy`, `mv_font_retain`, `mv_font_text_width`, `mv_font_text_height`, `mv_font_draw` | `mv.draw_text`, `mv.font`, `mv.load_font`, `mv.write`, `mv.change_text`, `mv.delete_text`, `mv.text_size` | `text`, `lua_text_ownership`, `visual_font`, `visual_text_move` |
| Retained registry text | `mv_text_entry_font`, `mv_text_entry_font_owned`, `mv_text_entry_font_clear`, `mv_window_draw_texts` | Lua live font descriptors; Rust retained text handles and explicit frame pass | `text_font`, `text_registry`, `input`, `visual_font` |
| [Fade](fades.md) | `mv_fade_start`, `mv_fade_step`, `mv_fade_active`, `mv_fade_queue_push`, `mv_fade_queue_step`, `mv_fade_queue_active`, `mv_window_draw_fade` | `mv.fade_to`, `mv.fade_on`, `mv.fade_off` take milliseconds; `mv.fade_active` and `mv.fade_color` query the queue and overlay | `fade_queue`, `lua_fade`, `lua_legacy_globals`, `alpha7_fade_parity`, `visual_fade` |
| Platform time | `mv_platform_time`, `mv_platform_wait`, `mv_monotonic_time` | `mv.time_seconds` reads monotonic wall time. See [process timing](lua-processes.md#process-timing) for logical activation time. | `platform_wait`, `headless_platform_time`, `lua_monotonic_time`, `lua_delta_sleep` |
| Platform diagnostics | `mv_platform_diagnostic_snapshot` | `mv.debug_stats().resources` includes available window/audio gauges; `mv.debug_stats().rendering` exists only when window metrics are available and includes completed frames plus standard-context retained commands when available. | `platform_diagnostics`, `lua_api_validation`, Rust `diagnostics` |
| Pseudorandom integers | — | `mv.rand` draws from the shared Lua math generator. `mv.rand_seed()` and `mv.rand_seed(seed)` reseed it. | `lua_rand` |

## C platform types

| C types | Meaning and Lua relationship |
| --- | --- |
| `MvDrawState`, `MvFade`, `MvFadeTransition`, `MvFadeQueue` | C color and fade state. Lua uses color channels and the shared native queue. |
| `MvImage`, `MvImageRegion`, `MvImageTransform` | Reference-counted opaque C image and copied region and transform values. File loads share live normalized-path textures; release each returned reference. Lua uses managed image objects and drawing arguments. |
| `MvImageBlit`, `MvImageBlitMode`, `MvImageFormat` | Copy options, blend mode and encoded format for [mutable images](images.md#mutable-images). Lua uses an options table and strings. |
| `MvImageAnimationFrame` | Copied image descriptor and duration for retained native process animations. |
| `MvWindowMode`, `MvWindowState`, `MvWindowOptions` | Window mode and observed state enums and startup options. Non-windowed modes and state controls require desktop GLFW. Additive resizable open functions avoid changing the `MvWindowOptions` layout. |
| `MvGameResolution`, `MvScaleMode` | Logical game dimensions and integer/fit presentation mode. |
| `MvImageGraphic` | Copied native process image selection with a retained image and signed pivot. Lua still owns its image graph descriptors separately. |
| `MvFont` | Opaque reference-counted C font. Lua font descriptions retain managed font resources. |
| `MvPlatformDiagnosticSnapshot` | Copied shared window/audio gauges. Lua includes only available scopes in `mv.debug_stats()`. |

| C enum | C constants | Lua relationship |
| --- | --- | --- |
| `MvWindowMode` | `MV_WINDOW_MODE_WINDOWED`, `MV_WINDOW_MODE_BORDERLESS`, `MV_WINDOW_MODE_FULLSCREEN` | Lua exposes the corresponding `WINDOW_MODE_*` strings on `mv` and through `import_globals()`. Transitions are unavailable on Wayland. |
| `MvWindowState` | `MV_WINDOW_STATE_NORMAL`, `MV_WINDOW_STATE_MINIMIZED`, `MV_WINDOW_STATE_MAXIMIZED` | Lua returns `"normal"`, `"minimized"` or `"maximized"` from `window_state()`. |
| `MvScaleMode` | `MV_SCALE_INTEGER`, `MV_SCALE_FIT` | Lua exposes `SCALE_INTEGER` and `SCALE_FIT` on `mv` and through `import_globals()`. |
| `MvImageBlitMode` | `MV_IMAGE_BLIT_ALPHA`, `MV_IMAGE_BLIT_REPLACE` | Lua uses the `blend` strings `"alpha"` and `"replace"`. |
| `MvImageFormat` | `MV_IMAGE_FORMAT_PNG` | Lua uses the format string `"png"`. |

C resources must be destroyed before closing their window. Lua resource wrappers
retain their native resources. Direct C drawing is immediate; Lua drawing is
scheduled by the existing process runtime. C clip and scroll are frame state;
Lua exposes process descriptors. The headless backend cannot open a window or
load images or fonts. Asset metadata parsers remain separately available when
asset support is enabled.

`platform_api_map` checks function and type names across this map and the input
and audio maps against `platform.h`. It does not certify contracts, enum values,
Lua parity, or behavior. See the individual maps for those checks and limits.

`MvColor` is declared in the backend-independent `graphic.h` and remains available through `platform.h`. Its four-byte layout is unchanged.

Window modes are documented in the [window modes guide](window-modes.md). The
mode startup setting and runtime setter are supported by desktop GLFW except
Wayland. Other backends do not support non-windowed modes. A fixed game size
does not change the host's HiDPI flags.

## Android Back behavior

While an Android graphics window is open, Back requests window closure through
`mv_window_should_close`. C hosts must observe that request and perform their
normal cleanup. The Lua host stops through its existing loop and closes live
processes and resources before closing the window. Back does not force process
termination. Other input events still pass to the raylib handler. The handler
is restored when the window closes. No new public key or lifecycle API is added.
See [Android verification](../development/android.md) for emulator evidence and limits.
Persistent files use the separate [storage API](storage.md).
