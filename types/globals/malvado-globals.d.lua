-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
--
-- Global definitions for the Lua Language Server (LuaLS). Opt-in.
--
-- Enable this file only for projects that call
-- `require("malvado").import_globals()` in their entry point. Projects that
-- use the namespaced API (`local mv = require("malvado")`) do not need these
-- globals: remove this file (or the library entry) from .luarc.json.
--
-- This file only declares the globals installed by import_globals(); it does
-- not execute runtime functionality. See malvado.d.lua for the full module.

---@overload fun(path: string, format?: nil): string
---@param path string
---@param format "json"
---@return MvJsonValue
function asset_read(path, format) end

---@param value MvJsonValue?
---@param options? MvJsonEncodeOptions
---@return string
function json_encode(value, options) end
---@param text string
---@return MvJsonValue
function json_decode(text) end
---@param table? table
---@return table
function json_array(table) end
---@type userdata
JSON_NULL = nil

---@return string
function storage_dir() end
---@overload fun(path: string, format?: nil): string?
---@param path string
---@param format "json"
---@return MvJsonValue?
function storage_read(path, format) end
---@overload fun(path: string, bytes: string, format?: nil): boolean
---@param path string
---@param value MvJsonValue?
---@param format "json"
---@return boolean
function storage_write(path, value, format) end
---@param path string
---@return boolean
function storage_exists(path) end
---@param path string
---@return boolean
function storage_delete(path) end
---@param path? string
---@return MvStorageEntries?
function storage_list(path) end
---@param path string
---@return boolean
function storage_mkdir(path) end

---@param a number
---@param b number
---@param amount number
---@return number
function lerp(a, b, amount) end
---@param a number
---@param b number
---@param value number
---@return number
function inverse_lerp(a, b, value) end
---@param value number
---@param minimum number
---@param maximum number
---@return number
function clamp(value, minimum, maximum) end
---@param value number
---@param minimum number
---@param maximum number
---@return number
function wrap(value, minimum, maximum) end
---@param value number
---@param input_minimum number
---@param input_maximum number
---@param output_minimum number
---@param output_maximum number
---@return number
function remap(value, input_minimum, input_maximum, output_minimum, output_maximum) end
---@param value number
---@param target number
---@param maximum_delta number
---@return number
function approach(value, target, maximum_delta) end
---@param angle number
---@return number
function normalize_angle(angle) end
---@param from number
---@param to number
---@param amount number
---@return number
function lerp_angle(from, to, amount) end
---@param from number
---@param to number
---@return number
function angle_difference(from, to) end
---@param from number
---@param to number
---@param maximum_delta number
---@return number
function angle_towards(from, to, maximum_delta) end
---@param angle number
---@param distance number
---@return number dx
---@return number dy
function displacement(angle, distance) end
---@param distance_or_handle number|MvProcess
function advance(distance_or_handle, ...) end
---@param dx_or_handle number|MvProcess
---@param dy number
function move(dx_or_handle, dy, ...) end
---@param target MvProcess|MvPoint
---@param maximum_delta number
function move_towards(target, maximum_delta, ...) end
---@param angle_or_handle number|MvProcess
function turn(angle_or_handle, ...) end
---@param target MvProcess|MvPoint
function turn_towards(target, ...) end
---@param target MvProcess|MvPoint
---@return number
function distance(target, ...) end
---@param target MvProcess|MvPoint
---@return number
function angle_between(target, ...) end
---@param target MvProcess|MvPoint
---@return number
---@return number
function direction(target, ...) end

---@meta

---Return a fresh, 1-indexed copy of this game's command-line arguments.
---Available during startup. The array is empty when no arguments were passed.
---@return string[] arguments
function game_args() end

---@param level MvLogLevel
---@param message string
function log(level, message) end
---@param level MvLogLevel
function set_log_level(level) end
---@return MvLogLevel
function log_level() end
---@return MvDebugStats
function debug_stats() end
---@param options MvDebugSetting
function set_debug(options) end
---@return MvDebugOptions
function debug_config() end
LOG_TRACE = "trace"
LOG_DEBUG = "debug"
LOG_INFO = "info"
LOG_WARN = "warn"
LOG_ERROR = "error"
LOG_OFF = "off"

---Define a process. Calling this table defines a process and returns its
---constructor; calling the constructor spawns the process and returns its
---handle. The table also exposes `process.spawn`, `process.find`,
---`process.kill`, the other process operations and the SIGNAL_* constants.
---@type MvProcessNamespace
process = {}

---@param constructor MvProcessConstructor
---@param fields? table
---@param options? MvSpawnOptions
---@return MvProcess handle
function spawn(constructor, fields, options) end

---@param constructor MvProcessConstructor
---@return MvProcess[] handles
function find(constructor) end

---@param handle MvProcess
---@param options? MvTreeQueryOptions
---@return MvProcess[] children
function children(handle, options) end

---@param handle MvProcess
---@param options? MvTreeQueryOptions
---@return MvProcess[] descendants
function descendants(handle, options) end

---@return MvSnapshot snapshot
function snapshot() end

function frame() end

---@param handle MvProcess
---@overload fun(handle: MvProcess, signal: "kill"):boolean
---@param signal MvSignal
function signal(handle, signal) end

---@param handle MvProcess
---@param signal MvSignal
---@param options? MvTreeSignalOptions
function signal_tree(handle, signal, options) end

---Set an integer priority. The one-argument form requires the scheduled process coroutine.
---@overload fun(priority: integer)
---@param handle MvProcess
---@param priority integer
function set_priority(handle, priority) end

---@param handle MvProcess
---@return integer priority
function get_priority(handle) end

---Kill a process. With no handle, kill the currently scheduled process from its own coroutine.
---Self-kill stops the process immediately and does not return to it.
---@overload fun()
---@param handle MvProcess
---@return boolean killed Whether the target was live.
function kill(handle) end

---@param handle MvProcess
---@return boolean alive
function alive(handle) end

---@param handle MvProcess
---@param options? MvTreeSignalOptions
function kill_tree(handle, options) end

---@param handle MvProcess
---@return MvProcessStatusName status
function status(handle) end

---@param handle MvProcess
---@param message any
function send(handle, message) end

---Remove and return the next queued message, or nil when the queue is empty. False is a valid message.
---With no argument, read from the currently scheduled process coroutine.
---@overload fun():any
---@param handle MvProcess
---@return any message
function recv(handle) end

---@param body fun()
---@param options? MvStartOptions
function start(body, options) end

---Set the default cadence for future Lua processes in the running game.
---Existing processes keep their current cadence.
---@param fps integer Activations per 60 eligible logical ticks (0..60). Both 0 and 60 run every tick.
function set_fps(fps) end

---@param options MvRectOptions
---@return MvGraphic
function rect(options) end

---@param options MvCircleOptions
---@return MvGraphic
function circle(options) end

---Create a fixed screen-space clip for a process.
---@param options MvRegionOptions
---@return MvRegion
function region(options) end

---Create an absolute offset that is subtracted from one process's drawing.
---@param x number
---@param y number
---@return MvScroll
function scroll(x, y) end

---Check whether two axis-aligned rectangles overlap.
---@param a MvWorldRect
---@param b MvWorldRect
---@return boolean overlaps
function rect_overlaps(a, b) end

---Check whether a rectangle contains a point.
---@param rect MvWorldRect
---@param x number
---@param y number
---@return boolean contains
function rect_contains(rect, x, y) end

---Create a managed explicit camera. An empty table selects (0, 0) and the full logical window.
---@param options MvCameraCreateOptions
---@return MvCamera camera
function camera_create(options) end

---@overload fun(x: number, y: number)
---@param camera MvCamera
---@param x number
---@param y number
function camera_set(camera, x, y) end

---@overload fun(dx: number, dy: number)
---@param camera MvCamera
---@param dx number
---@param dy number
function camera_move(camera, dx, dy) end

---@overload fun(camera: MvCamera, target: MvProcess)
---@param target MvProcess
function camera_follow(target) end

---@param camera? MvCamera
---@return number x
---@return number y
function camera_position(camera) end

---Close an explicit camera. Repeated calls for the same camera are safe.
---@param camera MvCamera
function camera_destroy(camera) end

---@overload fun(zoom: number)
---@param camera MvCamera
---@param zoom number
function camera_set_zoom(camera, zoom) end

---@param camera? MvCamera
---@return number zoom
function camera_zoom(camera) end

---@overload fun(x: number, y: number):number, number
---@param camera MvCamera
---@param x number
---@param y number
---@return number world_x
---@return number world_y
function camera_to_world(camera, x, y) end

---@overload fun(x: number, y: number):number, number
---@param camera MvCamera
---@param x number
---@param y number
---@return number screen_x
---@return number screen_y
function camera_to_screen(camera, x, y) end

---@return MvCollisionWorld world
function world_create() end

---@type fun(shape: MvCollisionShape, point: MvCollisionPoint, transform?: MvCollisionTransform):boolean
function collision_contains(shape, point, transform) end
---@type fun(shape: MvCollisionShape, from: MvCollisionPoint, to: MvCollisionPoint, transform?: MvCollisionTransform):MvRayHit?
function collision_raycast(shape, from, to, transform) end
---@type fun(shape: MvCollisionShape, options?: MvProcessQueryOptions):MvProcess[]
function process_query(shape, options) end
---@type fun(from: MvCollisionPoint, to: MvCollisionPoint, options?: MvProcessRayFilter):MvProcessRayHit?
function process_raycast(from, to, options) end
---@type fun(world: MvCollisionWorld, from: MvCollisionPoint, to: MvCollisionPoint):MvWorldRayHit?
function world_raycast(world, from, to) end
---@type fun(world: MvCollisionWorld, shape: MvCollisionShape, transform?: MvCollisionTransform):integer[]
function world_overlap_all(world, shape, transform) end
---@type fun(world: MvCollisionWorld, id: integer):MvWorldRect?
function world_get_rect(world, id) end
---@type fun(world: MvCollisionWorld, id: integer, options: MvWorldRectUpdate)
function world_update_rect(world, id, options) end
---@type fun(world: MvCollisionWorld, id: integer):boolean
function world_remove_rect(world, id) end
---@type fun(world: MvCollisionWorld):MvWorldRectEntry[]
function world_rects(world) end

---Add a rectangle to the world and return its ID.
---@param world MvCollisionWorld
---@param rect MvWorldRect
---@return integer id
function world_add_rect(world, rect) end

---Return the first overlapping rectangle ID, or nil.
---@param world MvCollisionWorld
---@param shape MvCollisionShape
---@param transform? MvCollisionTransform
---@return integer|nil id
function world_overlap(world, shape, transform) end

---Sweep a shape through the world without moving it.
---@param world MvCollisionWorld
---@param shape MvCollisionShape
---@param options MvWorldSweepOptions
---@return MvSweepResult result
function world_sweep(world, shape, options) end

---Test a live process collider at its current or hypothetical position.
---The contextual form uses the scheduled process and its `world` field.
---@overload fun(options?: MvWorldCollisionOptions):integer|nil
---@param world MvCollisionWorld
---@param process MvProcess
---@param options? MvWorldCollisionOptions
---@return integer|nil id
function world_collision(world, process, options) end

---@overload fun(world: MvCollisionWorld, process: MvProcess, dx: number, dy: number):MvMoveResult
---@param dx number
---@param dy number
---@return MvMoveResult result
function world_move(dx, dy) end

---@overload fun(path: string, options: MvLoadAssetPivotOptions):MvImage
---@overload fun(path: string, options: {format: "png"}):MvImage
---@overload fun(path: string, options: {format: "fpg"}):MvFpg
---@overload fun(path: string, options: {format: "fpg-manifest"}):MvFpgManifest
---@overload fun(path: string, options: {format: "atlas"|"aseprite"}):MvAtlas
---@param path string
---@param options? MvLoadAssetOptions
---@return MvImage|MvAtlas|MvFpg|MvFpgManifest
function load_asset(path, options) end

---Set the asset directory relative to the game directory. Use nil or "." to reset.
---@param path? string
function set_assets_dir(path) end

---Return the current absolute asset directory.
---@return string directory
function get_assets_dir() end

---@param path string
---@param options? MvLoadImageOptions
---@return MvImage image
function load_image(path, options) end

---@param path string Asset path to a PNG.
---@param source MvPalette Original colors used by the PNG.
---@return MvImage image
function load_indexed_image(path, source) end

---@param image MvImage
---@return integer width
---@return integer height
function image_size(image) end

---Create a mutable image. Requires an open window.
---@param width integer Width in 1..8192.
---@param height integer Height in 1..8192.
---@param color? MvColor Initial color. Default: TRANSPARENT.
---@return MvImage image
function image_create(width, height, color) end

---Copy an image to a new mutable image.
---@param image MvImage
---@return MvImage copy
function image_clone(image) end

---Copy a region to a new mutable image.
---@param image MvImage
---@param region MvImageSource
---@return MvImage copy
function image_crop(image, region) end

---Check if the pixels of an image can change.
---@param image MvImage
---@return boolean
function image_is_mutable(image) end

---Read one pixel of a mutable image. Coordinates start at zero.
---@param image MvImage
---@param x integer
---@param y integer
---@return MvColorRGBA color
function image_get_pixel(image, x, y) end

---Replace one pixel of a mutable image. Coordinates start at zero.
---@param image MvImage
---@param x integer
---@param y integer
---@param color MvColor
function image_set_pixel(image, x, y, color) end

---Replace all pixels of a mutable image.
---@param image MvImage
---@param color? MvColor Default: TRANSPARENT.
function image_clear(image, color) end

---Replace the pixels of a region, including alpha.
---@param image MvImage
---@param color MvColor
---@param region MvImageSource
function image_fill(image, color, region) end

---Read packed RGBA bytes, one row after another from the top.
---@param image MvImage
---@param region? MvImageSource Default: the whole image.
---@return string pixels
function image_get_pixels(image, region) end

---Replace packed RGBA bytes. The string must have width * height * 4 bytes.
---@param image MvImage
---@param pixels string
---@param region? MvImageSource Default: the whole image.
function image_set_pixels(image, pixels, region) end

---Copy pixels to a mutable image. Pixels outside the destination are skipped.
---@param destination MvImage
---@param source MvImage
---@param options? MvImageBlitOptions
function image_blit(destination, source, options) end

---Return the image as encoded bytes. This function does not write files.
---@param image MvImage
---@param format "png"
---@return string bytes
function image_encode(image, format) end

---Write the image to a PNG file. Relative paths use the current working directory.
---@param image MvImage
---@param path string Path that ends in .png.
---@return true
function image_save(image, path) end

---Queue an image draw until the process next activates.
---Must be called inside a process.
---@param options MvDrawImageOptions
function draw_image(options) end

---@param image MvImage
---@param json string
---@return MvAtlas atlas
function parse_atlas(image, json) end

---@param image MvImage
---@param json string
---@return MvAtlas atlas
function parse_aseprite(image, json) end

---@param atlas MvAtlas
---@param id_or_name integer|string Exact sprite name or positive ID.
---@return MvSpriteInfo|nil info
function atlas_sprite_info(atlas, id_or_name) end

---@param atlas MvAtlas
---@param name string
---@return integer|nil id
function atlas_sprite_id(atlas, name) end

---@param atlas MvAtlas
---@param name string
---@param elapsed_ms number Finite milliseconds from 0 to 1e12.
---@param options? MvNamedAnimationOptions
---@return integer sprite_id
function atlas_animation_frame(atlas, name, elapsed_ms, options) end

---Sample a reusable animation descriptor at a time in milliseconds.
---This does not change any process playback clock.
---@param animation MvAnimation
---@param elapsed_ms number
---@return MvGraphic graphic
function animation_sample(animation, elapsed_ms) end

---Read elapsed playback in milliseconds. Returns nil without an active animation.
---The no-argument form requires the currently scheduled process coroutine.
---@overload fun():number|nil
---@param handle MvProcess
---@return number|nil elapsed_ms
function animation_elapsed(handle) end

---Check whether a non-looping animation has played through its final frame.
---The no-argument form requires the currently scheduled process coroutine.
---@overload fun():boolean
---@param handle MvProcess
---@return boolean finished
function animation_finished(handle) end

---Return the number of sprites.
---@param fpg MvFpg
---@return integer count
function fpg_count(fpg) end

---Return the sprite ID at a one-based index, or nil.
---@param fpg MvFpg
---@param index integer
---@return integer|nil id
function fpg_id_at(fpg, index) end

---Return the 768 original six-bit RGB bytes.
---@param fpg MvFpg
---@return string palette
function fpg_palette(fpg) end

---Return the 576 original gamma bytes.
---@param fpg MvFpg
---@return string gamma
function fpg_gamma(fpg) end

---Read a sprite entry, or return nil if it is missing.
---@param fpg MvFpg
---@param id integer
---@return MvFpgSprite|nil sprite
function fpg_sprite(fpg, id) end

---Read a zero-based control point, or return nil if it is missing.
---@param fpg MvFpg
---@param id integer
---@param index integer
---@return MvFpgPoint|nil point
function fpg_point(fpg, id, index) end

---Return RGBA bytes, or nil if the sprite is missing.
---@param fpg MvFpg
---@param id integer
---@param options? MvFpgConversionOptions
---@return string|nil bytes
function fpg_rgba(fpg, id, options) end

---Create an independent image in an open window, or return nil if the sprite is missing.
---@param fpg MvFpg
---@param id integer
---@param options? MvFpgConversionOptions
---@return MvImage|nil image
function fpg_image(fpg, id, options) end

---Encode an indexed PNG, or return nil if the sprite is missing.
---@param fpg MvFpg
---@param id integer
---@param options? MvFpgConversionOptions
---@return string|nil bytes
function fpg_png(fpg, id, options) end

---Encode the sprite metadata as a JSON manifest.
---@param fpg MvFpg
---@param options? MvFpgConversionOptions
---@return string json
function fpg_json(fpg, options) end

---Return the number of sprites.
---@param manifest MvFpgManifest
---@return integer count
function manifest_count(manifest) end

---Return the sprite ID at a one-based index, or nil.
---@param manifest MvFpgManifest
---@param index integer
---@return integer|nil id
function manifest_id_at(manifest, index) end

---Return the 768 original six-bit RGB bytes.
---@param manifest MvFpgManifest
---@return string palette
function manifest_palette(manifest) end

---Return the 576 original gamma bytes.
---@param manifest MvFpgManifest
---@return string gamma
function manifest_gamma(manifest) end

---Read a sprite entry, or return nil if it is missing.
---@param manifest MvFpgManifest
---@param id integer
---@return MvManifestSprite|nil sprite
function manifest_sprite(manifest, id) end

---Read a zero-based control point, or return nil if it is missing.
---@param manifest MvFpgManifest
---@param id integer
---@param index integer
---@return MvFpgPoint|nil point
function manifest_point(manifest, id, index) end

---Read the palette index zero transparency flag.
---@param manifest MvFpgManifest
---@return boolean transparent_zero
function manifest_transparent_zero(manifest) end

---@param atlas MvAtlas
---@param name string
---@return integer[]|nil color
function atlas_animation_color(atlas, name) end

---@param atlas MvAtlas
---@return integer[]|nil color
function atlas_pivot_color(atlas) end

---@param atlas MvAtlas
---@param name string
---@return integer|nil repeats
function atlas_animation_repeats(atlas, name) end

---Queue an atlas sprite draw with its metadata pivot until the process next activates.
---Must be called inside a process.
---@param options MvDrawSpriteOptions
function draw_sprite(options) end

---@overload fun(id_or_name: integer|string):MvGraphic
---@overload fun(library: MvAtlas, id_or_name: integer|string):MvGraphic
---@param library MvFpg|MvFpgManifest
---@param id integer
---@return MvGraphic
function graph(library, id) end

---Create an animation descriptor from an atlas animation or a frame list.
---@overload fun(name: string, options?: MvNamedAnimationOptions):MvAnimation
---@overload fun(library: MvAtlas, name: string, options?: MvNamedAnimationOptions):MvAnimation
---@overload fun(library: MvGraphicLibrary, sequence: integer[], options?: MvAnimationOptions):MvAnimation
---@param sequence integer[]
---@param options? MvAnimationOptions
---@return MvAnimation
function animation(sequence, options) end

---@param options MvFontOptions
---@return MvFont font
function font(options) end

---@param options MvLoadFontOptions
---@return MvFont font
function load_font(options) end

---Create persistent text owned by the current process.
---The text stays visible until it is deleted with `delete_text` or until its
---owning process terminates or is killed. Returns a numeric text ID.
---@param options MvWriteOptions
---@return integer id
function write(options) end

---Change a persistent text partially. Only provided fields change.
---@param id integer
---@param options MvChangeTextOptions
function change_text(id, options) end

---Delete a persistent text immediately.
---@param id integer
function delete_text(id) end

---Measure text in pixels without drawing it.
---@overload fun(font: MvFont, text: string):integer, integer
---@overload fun(id: integer):integer, integer
function text_size(font, text) end

---Queue immediate text until the process next runs.
---@param options MvDrawTextOptions
function draw_text(options) end

---@type MvPaletteColor
BLACK = nil

---@type MvPaletteColor
WHITE = nil

---@type MvPaletteColor
TRANSPARENT = nil

---@type MvPaletteColor
GRAY = nil

---@type MvPaletteColor
LIGHT_GRAY = nil

---@type MvPaletteColor
DARK_GRAY = nil

---@type MvPaletteColor
RED = nil

---@type MvPaletteColor
GREEN = nil

---@type MvPaletteColor
BLUE = nil

---@type MvPaletteColor
YELLOW = nil

---@type MvPaletteColor
CYAN = nil

---@type MvPaletteColor
MAGENTA = nil

---@type MvPaletteColor
ORANGE = nil

---@type MvPaletteColor
PURPLE = nil

---@type MvPaletteColor
PINK = nil

---@type MvPaletteColor
BROWN = nil

---@param color MvColor
function set_color(color) end

---@param color MvColor
function clear_screen(color) end

---@param options {color: MvColor, duration_ms?: number}
function fade_to(options) end

---@param duration_ms? number Default 250 ms.
function fade_off(duration_ms) end

---@param duration_ms? number Default 250 ms.
function fade_on(duration_ms) end

---@return boolean active
function fade_active() end

---@return MvColorRGBA color
function fade_color() end

---Queue a filled or outlined rectangle until the process next runs.
---@param options MvDrawRectOptions
function draw_rect(options) end

---Queue a filled or outlined circle until the process next runs.
---@param options MvDrawCircleOptions
function draw_circle(options) end

---Queue a line until the process next runs.
---@param options MvDrawLineOptions
function draw_line(options) end

---Queue one world pixel until the process next runs.
---@param options MvDrawPointOptions
function draw_point(options) end

---Queue a filled or outlined triangle until the process next runs.
---@param options MvDrawTriangleOptions
function draw_triangle(options) end

---Queue a filled or outlined ellipse until the process next runs.
---@param options MvDrawEllipseOptions
function draw_ellipse(options) end

---Queue a filled or outlined polygon until the process next runs.
---@param options MvDrawPolygonOptions
function draw_polygon(options) end

---Queue connected lines until the process next runs. They can cross.
---@param options MvDrawPolylineOptions
function draw_polyline(options) end

---Queue a curved line around a center until the process next runs.
---@param options MvDrawArcOptions
function draw_arc(options) end

---Queue a filled or outlined circle sector until the process next runs.
---@param options MvDrawSectorOptions
function draw_sector(options) end

---Queue a Bezier curve until the process next runs.
---@param options MvDrawBezierOptions
function draw_bezier(options) end

---@param title string
function set_title(title) end

---Request a window size during a running game. In headless mode, update the virtual size.
---@param width integer Positive logical width in C int range.
---@param height integer Positive logical height in C int range.
function set_window_size(width, height) end

---Read the current size in logical pixels once startup begins. In headless mode, return the virtual size.
---@return integer width
---@return integer height
function window_size() end
--- True for a logical window-size change committed to the current tick.
function window_resized() end
--- Read the signed logical desktop position.
function window_position() end
--- Request a signed logical desktop position.
function set_window_position(x, y) end
--- Request centering in the monitor work area.
function window_center() end
--- Request minimization.
function window_minimize() end
--- Request maximization.
function window_maximize() end
--- Restore a minimized or maximized window.
function window_restore() end
--- Return "normal", "minimized", or "maximized".
function window_state() end
--- Return whether the window has focus.
function window_focused() end

---@return integer width
---@return integer height
function game_size() end

---@param x number
---@param y number
---@return number|nil game_x
---@return number|nil game_y
function window_to_game(x, y) end

---@return number|nil game_x
---@return number|nil game_y
function mouse_game_position() end

---@param mode MvWindowMode
function set_window_mode(mode) end

---@return MvWindowMode mode
function window_mode() end

---@type "integer"
SCALE_INTEGER = "integer"
---@type "fit"
SCALE_FIT = "fit"

---@param title string
function set_title(title) end

---@type "windowed"
WINDOW_MODE_WINDOWED = "windowed"
---@type "borderless"
WINDOW_MODE_BORDERLESS = "borderless"
---@type "fullscreen"
WINDOW_MODE_FULLSCREEN = "fullscreen"

---Read the monotonic clock in seconds for elapsed wall time.
---@return number seconds
function time_seconds() end

---@return integer
function game_ticks() end
---@return number
function game_time_ms() end
---@return number
function time_ms() end
---@param milliseconds number
function wait(milliseconds) end
---@param milliseconds number
---@return MvTimer
function timer_create(milliseconds) end
---@param timer MvTimer
---@return number
function timer_elapsed(timer) end
---@param timer MvTimer
---@return number
function timer_remaining(timer) end
---@param timer MvTimer
---@return boolean
function timer_finished(timer) end
---@param timer MvTimer
---@param milliseconds? number Omit the duration or pass nil to reuse it.
function timer_reset(timer, milliseconds) end
---@param timer MvTimer
function timer_pause(timer) end
---@param timer MvTimer
function timer_resume(timer) end
---@param timer MvTimer
---@return boolean
function timer_paused(timer) end

---Return a pseudorandom integer in [min, max] from Lua's shared generator.
---@param min integer
---@param max integer
---@return integer value
function rand(min, max) end

---Reseed the generator shared by `rand` and `math.random`.
---With no arguments, generate a seed automatically. Both forms return no values.
---@overload fun()
---@param seed integer Seed for a repeatable sequence.
function rand_seed(seed) end

---@param name MvKey
---@return boolean down
function key(name) end

---@param name MvKey
---@return boolean pressed
function key_pressed(name) end

---@param name MvKey
---@return boolean released
function key_released(name) end

---@return integer x
---@return integer y
function mouse_position() end

---@param button MvMouseButton
---@return boolean down
function mouse_button(button) end

---Check whether the button was pressed in the current tick. Reads are non-consuming.
---@param button MvMouseButton
---@return boolean pressed
function mouse_pressed(button) end

---Check whether the button was released in the current tick. Reads are non-consuming.
---@param button MvMouseButton
---@return boolean released
function mouse_released(button) end

---@param slot integer
---@return boolean connected
function pad_connected(slot) end

---@param slot integer
---@param name MvPadButton
---@return boolean down
function pad_button(slot, name) end

---Check whether the button was pressed in the current tick. Reads are non-consuming.
---@param slot integer
---@param name MvPadButton
---@return boolean pressed
function pad_pressed(slot, name) end

---Check whether the button was released in the current tick. Reads are non-consuming.
---@param slot integer
---@param name MvPadButton
---@return boolean released
function pad_released(slot, name) end

---@param slot integer
---@param name MvPadAxis
---@return number value
function pad_axis(slot, name) end

---@return string|nil character
function text_input_next() end

---@param enabled boolean
---@return boolean toggled
function text_input_set_keyboard(enabled) end

---@param path string
---@return MvSound sound
function load_sound(path) end

---@param sound MvSound
---@param options? MvSoundPlayOptions
---@return MvVoice|nil voice
function play_sound(sound, options) end

---@param voice MvVoice
function stop_sound(voice) end

---@param voice MvVoice
function pause_sound(voice) end

---@param voice MvVoice
function resume_sound(voice) end

---@param voice MvVoice
---@return boolean playing
function sound_playing(voice) end

---@param voice MvVoice
---@param volume number
function sound_volume(voice, volume) end

---@param path string
---@param options? MvMusicLoadOptions
---@return MvMusic music
function load_music(path, options) end

---@param music MvMusic
---@return boolean playing
function music_playing(music) end

---@param music MvMusic
---@param volume number
function music_volume(music, volume) end

---@param music MvMusic
function play_music(music) end

---@param music MvMusic
function update_music(music) end

---@param music MvMusic
function stop_music(music) end

---@param music MvMusic
function pause_music(music) end

---@param music MvMusic
function resume_music(music) end

---Query the current process against a process handle or constructor.
---Must be called inside a process. The table also exposes `collision.circle`,
---`collision.rect` and `collision.overlap`.
---@type MvCollisionNamespace
collision = {}

KEY_A = "a"
KEY_B = "b"
KEY_C = "c"
KEY_D = "d"
KEY_E = "e"
KEY_F = "f"
KEY_G = "g"
KEY_H = "h"
KEY_I = "i"
KEY_J = "j"
KEY_K = "k"
KEY_L = "l"
KEY_M = "m"
KEY_N = "n"
KEY_O = "o"
KEY_P = "p"
KEY_Q = "q"
KEY_R = "r"
KEY_S = "s"
KEY_T = "t"
KEY_U = "u"
KEY_V = "v"
KEY_W = "w"
KEY_X = "x"
KEY_Y = "y"
KEY_Z = "z"
KEY_0 = "0"
KEY_1 = "1"
KEY_2 = "2"
KEY_3 = "3"
KEY_4 = "4"
KEY_5 = "5"
KEY_6 = "6"
KEY_7 = "7"
KEY_8 = "8"
KEY_9 = "9"
KEY_ESCAPE = "escape"
KEY_SPACE = "space"
KEY_LEFT = "left"
KEY_RIGHT = "right"
KEY_UP = "up"
KEY_DOWN = "down"
KEY_ENTER = "enter"
KEY_TAB = "tab"
KEY_BACKSPACE = "backspace"
MOUSE_LEFT = "left"
MOUSE_MIDDLE = "middle"
MOUSE_RIGHT = "right"
PAD_A = "a"
PAD_B = "b"
PAD_X = "x"
PAD_Y = "y"
PAD_UP = "up"
PAD_DOWN = "down"
PAD_LEFT = "left"
PAD_RIGHT = "right"
PAD_LB = "lb"
PAD_RB = "rb"
PAD_BACK = "back"
PAD_START = "start"
PAD_LEFT_X = "left_x"
PAD_LEFT_Y = "left_y"
PAD_RIGHT_X = "right_x"
PAD_RIGHT_Y = "right_y"
PAD_LEFT_TRIGGER = "left_trigger"
PAD_RIGHT_TRIGGER = "right_trigger"
SIGNAL_SLEEP = "sleep"
SIGNAL_FREEZE = "freeze"
SIGNAL_WAKEUP = "wakeup"
SIGNAL_KILL = "kill"
STATUS_RUNNING = "running"
STATUS_SLEEPING = "sleeping"
STATUS_FROZEN = "frozen"
STATUS_DEAD = "dead"
TEXT_ALIGN_LEFT = "left"
TEXT_ALIGN_CENTER = "center"
TEXT_ALIGN_RIGHT = "right"
---@type fun():MvGameInfo
function game_info() end
---@param r integer
---@param g integer
---@param b integer
---@return MvColorRGBA
function rgb(r, g, b) end
---@param r integer
---@param g integer
---@param b integer
---@param a integer
---@return MvColorRGBA
function rgba(r, g, b, a) end
---@param hue number
---@param saturation number
---@param value number
---@param alpha? integer
---@return MvColorRGBA
function hsv(hue, saturation, value, alpha) end
---@param hue number
---@param saturation number
---@param lightness number
---@param alpha? integer
---@return MvColorRGBA
function hsl(hue, saturation, lightness, alpha) end
---@param text string
---@return MvColorRGBA
function color_from_hex(text) end
---@param color MvColor
---@return string
function color_to_hex(color) end
---@param color MvColor
---@return number, number, number, integer
function color_to_hsv(color) end
---@param color MvColor
---@return number, number, number, integer
function color_to_hsl(color) end
---@param from MvColor
---@param to MvColor
---@param amount number
---@return MvColorRGBA
function color_lerp(from, to, amount) end
---@param color MvColor
---@param amount number
---@return MvColorRGBA
function color_lighten(color, amount) end
---@param color MvColor
---@param amount number
---@return MvColorRGBA
function color_darken(color, amount) end
---@param color MvColor
---@return MvColorRGBA
function color_grayscale(color) end
---@param color MvColor
---@param alpha integer
---@return MvColorRGBA
function color_with_alpha(color, alpha) end
---@param colors MvColor[]
---@return MvPalette
function palette_create(colors) end
---@param palette MvPalette
---@return integer
function palette_size(palette) end
---@param palette MvPalette
---@param index integer
---@return MvColorRGBA
function palette_get(palette, index) end
---@param palette MvPalette
---@param index integer
---@param color MvColor
function palette_set(palette, index, color) end
---@param palette MvPalette
---@return MvColorRGBA[]
function palette_colors(palette) end
---@param palette MvPalette
---@return MvPalette
function palette_clone(palette) end
---@param palette MvPalette
---@param color MvColor
---@return integer
function palette_find(palette, color) end
---@param palette MvPalette
---@param options MvPaletteRotateOptions
function palette_rotate(palette, options) end
