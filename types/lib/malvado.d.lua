-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
--
-- Malvado Lua module definition for the Lua Language Server (LuaLS).
-- This file describes the public API without executing runtime functionality.
--
-- Use the namespaced API:
--   local mv = require("malvado")
--   mv.write { ... }
--
-- Or install the same functions as globals (opt-in):
--   require("malvado").import_globals()
--   write { ... }

---@meta malvado

---@class MvGameInfo
---@field name string? Managed project name, when supplied.
---@field version string? Managed project version, when supplied.
---@field id string? Managed project identifier, when supplied.

---@alias MvProcessConstructor fun(fields?: table, options?: MvSpawnOptions):MvProcess

---@class MvDebugNamespace
---@field set fun(options: MvDebugSetting)
---@field config fun():MvDebugOptions
---@field log fun(level: MvLogLevel, message: string)
---@field set_log_level fun(level: MvLogLevel)
---@field log_level fun():MvLogLevel
---@field stats fun():MvDebugStats
---@field LOG_TRACE "trace"
---@field LOG_DEBUG "debug"
---@field LOG_INFO "info"
---@field LOG_WARN "warn"
---@field LOG_ERROR "error"
---@field LOG_OFF "off"
---@alias MvLogLevel "trace"|"debug"|"info"|"warn"|"error"|"off"
---@class MvDebugOptions
---@field fps boolean? Show rendered frame-rate estimate.
---@field stats boolean? Show runtime tick and process counts.
---@field colliders boolean? Draw effective process collision shapes.
---@field world boolean? Draw stored obstacle rectangles of each live process's `world` as orange outlines.
---@field bounds boolean? Draw submitted graphic bounds.
---@field pivots boolean? Draw submitted graphic pivots.
---@field process_ids boolean? Draw process IDs and types.
---@alias MvDebugSetting boolean|MvDebugOptions
---@class MvDebugStats
---@field runtime MvRuntimeStats
---@field tick MvTickStats
---@field processes MvProcessStats
---@field process? MvCurrentProcessStats Present only during a process callback.
---@field scheduler MvSchedulerStats
---@field messages MvMessageStats
---@field resources MvResourceStats
---@field rendering? MvRenderingStats Present only when window metrics are available.
---@class MvRuntimeStats
---@field id string Stable 48-character lowercase hexadecimal runtime identity.
---@field time_ms integer Monotonic milliseconds; meaningful only when timestamp_available is true.
---@field timestamp_available boolean
---@class MvTickStats
---@field planned integer
---@field actual integer
---@class MvProcessStats
---@field total integer
---@field running integer
---@field sleeping integer
---@field frozen integer
---@class MvCurrentProcessStats
---@field id integer
---@field parent integer
---@field type integer
---@field status "running"|"sleeping"|"frozen"
---@class MvSchedulerStats
---@field spawned integer
---@field terminated integer
---@field native_callbacks integer
---@field planned_ticks integer
---@field dropped_ms number
---@class MvMessageStats
---@field pending integer
---@class MvResourceStats
---@field managed integer
---@field window? MvWindowResourceStats
---@field audio? MvAudioResourceStats
---@class MvWindowResourceStats
---@field textures integer
---@field fonts integer
---@class MvAudioResourceStats
---@field decoded_sound_samples integer
---@field music_streams integer
---@field sound_instances integer
---@class MvRenderingStats
---@field frames integer
---@field retained_commands? integer Present only when the standard presentation service is composed.

---@class MvProcessNamespace
---@field query fun(shape: MvCollisionShape, options?: MvProcessQueryOptions):MvProcess[]
---@field raycast fun(from: MvCollisionPoint, to: MvCollisionPoint, options?: MvProcessRayFilter):MvProcessRayHit?
---@field __call fun(_self: MvProcessNamespace, body: fun(self: MvProcess), options?: MvProcessDefineOptions):MvProcessConstructor Define a process. Returns a constructor; calling the constructor spawns the process and returns its handle. The body runs as a coroutine and receives `self`. Use `frame()` to yield until the next activation.
---@field define fun(body: fun(self: MvProcess), options?: MvProcessDefineOptions):MvProcessConstructor
---@field spawn fun(constructor: MvProcessConstructor, fields?: table, options?: MvSpawnOptions):MvProcess
---@field find fun(constructor: MvProcessConstructor):MvProcess[]
---@field children fun(handle: MvProcess, options?: MvTreeQueryOptions):MvProcess[]
---@field descendants fun(handle: MvProcess, options?: MvTreeQueryOptions):MvProcess[]
---@field snapshot fun():MvSnapshot
---@field frame fun()
---@field wait fun(milliseconds: number)
---@field signal (fun(handle: MvProcess, signal: "kill"):boolean)|(fun(handle: MvProcess, signal: MvSignal))
---@field signal_tree fun(handle: MvProcess, signal: MvSignal, options?: MvTreeSignalOptions)
---@field set_priority (fun(priority: integer))|(fun(handle: MvProcess, priority: integer)) The one-argument form requires the scheduled process coroutine.
---@field get_priority fun(handle: MvProcess):integer
---@field kill (fun())|(fun(handle: MvProcess):boolean) The no-argument form requires the scheduled process coroutine. Self-kill stops it immediately.
---@field alive fun(handle: MvProcess):boolean
---@field kill_tree fun(handle: MvProcess, options?: MvTreeSignalOptions)
---@field status fun(handle: MvProcess):MvProcessStatusName
---@field send fun(handle: MvProcess, message: any)
---@field recv (fun():any)|(fun(handle: MvProcess):any) Read the next message or nil when empty. The no-argument form requires the scheduled process coroutine.
---@field collision fun(source: MvProcess, target: MvProcess|MvProcessConstructor):MvProcess|nil
---@field collisions fun(source: MvProcess, target: MvProcess|MvProcessConstructor):MvProcess[]
---@field SIGNAL_SLEEP "sleep"
---@field SIGNAL_FREEZE "freeze"
---@field SIGNAL_WAKEUP "wakeup"
---@field SIGNAL_KILL "kill"
---@field STATUS_RUNNING "running"
---@field STATUS_SLEEPING "sleeping"
---@field STATUS_FROZEN "frozen"
---@field STATUS_DEAD "dead"

---@class MvInputNamespace
---@field key fun(name: MvKey):boolean
---@field key_pressed fun(name: MvKey):boolean
---@field key_released fun(name: MvKey):boolean
---@field mouse_position fun():integer, integer
---@field mouse_game_position fun():number|nil, number|nil
---@field mouse_button fun(button: MvMouseButton):boolean
---@field mouse_pressed fun(button: MvMouseButton):boolean
---@field mouse_released fun(button: MvMouseButton):boolean
---@field pad_connected fun(slot: integer):boolean
---@field pad_button fun(slot: integer, name: MvPadButton):boolean
---@field pad_pressed fun(slot: integer, name: MvPadButton):boolean
---@field pad_released fun(slot: integer, name: MvPadButton):boolean
---@field pad_axis fun(slot: integer, name: MvPadAxis):number
---@field text_input_next fun():string|nil
---@field text_input_set_keyboard fun(enabled: boolean):boolean
---@field KEY_A "a"
---@field KEY_B "b"
---@field KEY_C "c"
---@field KEY_D "d"
---@field KEY_E "e"
---@field KEY_F "f"
---@field KEY_G "g"
---@field KEY_H "h"
---@field KEY_I "i"
---@field KEY_J "j"
---@field KEY_K "k"
---@field KEY_L "l"
---@field KEY_M "m"
---@field KEY_N "n"
---@field KEY_O "o"
---@field KEY_P "p"
---@field KEY_Q "q"
---@field KEY_R "r"
---@field KEY_S "s"
---@field KEY_T "t"
---@field KEY_U "u"
---@field KEY_V "v"
---@field KEY_W "w"
---@field KEY_X "x"
---@field KEY_Y "y"
---@field KEY_Z "z"
---@field KEY_0 "0"
---@field KEY_1 "1"
---@field KEY_2 "2"
---@field KEY_3 "3"
---@field KEY_4 "4"
---@field KEY_5 "5"
---@field KEY_6 "6"
---@field KEY_7 "7"
---@field KEY_8 "8"
---@field KEY_9 "9"
---@field KEY_ESCAPE "escape"
---@field KEY_SPACE "space"
---@field KEY_LEFT "left"
---@field KEY_RIGHT "right"
---@field KEY_UP "up"
---@field KEY_DOWN "down"
---@field KEY_ENTER "enter"
---@field KEY_TAB "tab"
---@field KEY_BACKSPACE "backspace"
---@field MOUSE_LEFT "left"
---@field MOUSE_MIDDLE "middle"
---@field MOUSE_RIGHT "right"
---@field PAD_A "a"
---@field PAD_B "b"
---@field PAD_X "x"
---@field PAD_Y "y"
---@field PAD_UP "up"
---@field PAD_DOWN "down"
---@field PAD_LEFT "left"
---@field PAD_RIGHT "right"
---@field PAD_LB "lb"
---@field PAD_RB "rb"
---@field PAD_BACK "back"
---@field PAD_START "start"
---@field PAD_LEFT_X "left_x"
---@field PAD_LEFT_Y "left_y"
---@field PAD_RIGHT_X "right_x"
---@field PAD_RIGHT_Y "right_y"
---@field PAD_LEFT_TRIGGER "left_trigger"
---@field PAD_RIGHT_TRIGGER "right_trigger"

---@class MvGraphicsNamespace
---@field rect fun(options: MvRectOptions):MvGraphic
---@field circle fun(options: MvCircleOptions):MvGraphic
---@field region fun(options: MvRegionOptions):MvRegion
---@field scroll fun(x: number, y: number):MvScroll
---@field animation_elapsed (fun():number|nil)|(fun(handle: MvProcess):number|nil) The no-argument form requires the scheduled process coroutine.
---@field animation_finished (fun():boolean)|(fun(handle: MvProcess):boolean) The no-argument form requires the scheduled process coroutine.

---@class MvCollisionNamespace
---@field contains fun(shape: MvCollisionShape, point: MvCollisionPoint, transform?: MvCollisionTransform):boolean
---@field raycast fun(shape: MvCollisionShape, from: MvCollisionPoint, to: MvCollisionPoint, transform?: MvCollisionTransform):MvRayHit?
---@operator call(MvProcess|MvProcessConstructor): MvProcess|nil
---@field circle fun(options: MvCollisionCircleOptions):MvCollisionShape
---@field rect fun(options: MvCollisionRectOptions):MvCollisionShape
---@field overlap fun(shape_a: MvCollisionShape, shape_b: MvCollisionShape, options?: MvCollisionOverlapOptions):boolean

---@class MvFpgNamespace
---@field parse fun(bytes: string):MvFpg
---@field parse_manifest fun(json: string):MvFpgManifest

---@class MvCameraNamespace
---@field create fun(options: MvCameraCreateOptions):MvCamera
---@field set (fun(x: number, y: number))|(fun(camera: MvCamera, x: number, y: number))
---@field move (fun(dx: number, dy: number))|(fun(camera: MvCamera, dx: number, dy: number))
---@field follow (fun(target: MvProcess))|(fun(camera: MvCamera, target: MvProcess))
---@field position fun(camera?: MvCamera):number, number
---@field destroy fun(camera: MvCamera)
---@field set_zoom (fun(zoom: number))|(fun(camera: MvCamera, zoom: number))
---@field zoom fun(camera?: MvCamera):number
---@field to_world (fun(x: number, y: number):number, number)|(fun(camera: MvCamera, x: number, y: number):number, number)
---@field to_screen (fun(x: number, y: number):number, number)|(fun(camera: MvCamera, x: number, y: number):number, number)

---@class MvWindowNamespace
---@field set_mode fun(mode: MvWindowMode) Set the mode outside a drawing frame. Requires a live graphical game.
---@field mode fun():MvWindowMode Read the effective mode of the live graphical window.
---@field set_title fun(title: string)
---@field size fun():integer, integer
---@field set_size fun(width: integer, height: integer)
---@field resized fun():boolean Resize snapshot for the current logical tick.
---@field position fun():integer, integer Read signed logical desktop coordinates.
---@field set_position fun(x: integer, y: integer) Request signed logical coordinates.
---@field center fun() Request centering in the monitor work area.
---@field minimize fun() Request minimization.
---@field maximize fun() Request maximization.
---@field restore fun() Request restoration.
---@field state fun():"normal"|"minimized"|"maximized" Read observed state.
---@field focused fun():boolean Read observed focus without pausing processes.
---@field to_game fun(x: number, y: number):number|nil, number|nil Convert window coordinates to game coordinates.
---@alias MvWindowMode "windowed"|"borderless"|"fullscreen"
---@alias MvScaleMode "integer"|"fit"

---The `malvado` module.
---@class malvado
---@field debug MvDebugNamespace
---@field log fun(level: MvLogLevel, message: string)
---@field set_log_level fun(level: MvLogLevel)
---@field log_level fun():MvLogLevel
---@field debug_stats fun():MvDebugStats
---@field game_args fun():string[] Return a fresh copy of the current game's command-line arguments.
---@field set_debug fun(options: MvDebugSetting)
---@field debug_config fun():MvDebugOptions
---@field LOG_TRACE "trace"
---@field LOG_DEBUG "debug"
---@field LOG_INFO "info"
---@field LOG_WARN "warn"
---@field LOG_ERROR "error"
---@field LOG_OFF "off"
---@field process MvProcessNamespace
---@field time MvTimeNamespace
---@field storage MvStorageNamespace
---@field json MvJsonNamespace
---@field JSON_NULL userdata
---@field timer MvTimerNamespace
---@field input MvInputNamespace
---@field graphics MvGraphicsNamespace
---@field colors MvColorPalette
---@field collision MvCollisionNamespace
---@field world MvWorldNamespace
---@field fpg MvFpgNamespace Requires asset support.
---@field window MvWindowNamespace
---@field camera MvCameraNamespace
---@field game_size fun():integer, integer
---@field window_to_game fun(x: number, y: number):number|nil, number|nil
---@field mouse_game_position fun():number|nil, number|nil
---@field SCALE_INTEGER "integer"
---@field SCALE_FIT "fit"
---@field set_window_mode fun(mode: MvWindowMode)
---@field window_mode fun():MvWindowMode
---@field window_resized fun():boolean
---@field window_position fun():integer, integer
---@field set_window_position fun(x: integer, y: integer)
---@field window_center fun()
---@field window_minimize fun()
---@field window_maximize fun()
---@field window_restore fun()
---@field window_state fun():"normal"|"minimized"|"maximized"
---@field window_focused fun():boolean
---@field WINDOW_MODE_WINDOWED "windowed"
---@field WINDOW_MODE_BORDERLESS "borderless"
---@field WINDOW_MODE_FULLSCREEN "fullscreen"
---@field rgb fun(r: integer, g: integer, b: integer): MvColorRGBA
---@field rgba fun(r: integer, g: integer, b: integer, a: integer): MvColorRGBA
---@field hsv fun(hue: number, saturation: number, value: number, alpha?: integer): MvColorRGBA
---@field hsl fun(hue: number, saturation: number, lightness: number, alpha?: integer): MvColorRGBA
---@field color_from_hex fun(text: string): MvColorRGBA
---@field color_to_hex fun(color: MvColor): string
---@field color_to_hsv fun(color: MvColor): number, number, number, integer
---@field color_to_hsl fun(color: MvColor): number, number, number, integer
---@field color_lerp fun(from: MvColor, to: MvColor, amount: number): MvColorRGBA
---@field color_lighten fun(color: MvColor, amount: number): MvColorRGBA
---@field color_darken fun(color: MvColor, amount: number): MvColorRGBA
---@field color_grayscale fun(color: MvColor): MvColorRGBA
---@field color_with_alpha fun(color: MvColor, alpha: integer): MvColorRGBA
---@field palette_create fun(colors: MvColor[]): MvPalette
---@field palette_size fun(palette: MvPalette): integer
---@field palette_get fun(palette: MvPalette, index: integer): MvColorRGBA
---@field palette_set fun(palette: MvPalette, index: integer, color: MvColor)
---@field palette_colors fun(palette: MvPalette): MvColorRGBA[]
---@field palette_clone fun(palette: MvPalette): MvPalette
---@field palette_find fun(palette: MvPalette, color: MvColor): integer
---@field palette_rotate fun(palette: MvPalette, options: MvPaletteRotateOptions)
---@field color MvColorNamespace
---@field palette MvPaletteNamespace
---@field image MvImageNamespace
---@field draw MvDrawNamespace
local malvado = {}

---@param r integer
---@param g integer
---@param b integer
---@return MvColorRGBA
function malvado.rgb(r, g, b) end
---@param r integer
---@param g integer
---@param b integer
---@param a integer
---@return MvColorRGBA
function malvado.rgba(r, g, b, a) end
---@param hue number
---@param saturation number
---@param value number
---@param alpha? integer
---@return MvColorRGBA
function malvado.hsv(hue, saturation, value, alpha) end
---@param hue number
---@param saturation number
---@param lightness number
---@param alpha? integer
---@return MvColorRGBA
function malvado.hsl(hue, saturation, lightness, alpha) end
---@param text string
---@return MvColorRGBA
function malvado.color_from_hex(text) end
---@param color MvColor
---@return string
function malvado.color_to_hex(color) end
---@param color MvColor
---@return number, number, number, integer
function malvado.color_to_hsv(color) end
---@param color MvColor
---@return number, number, number, integer
function malvado.color_to_hsl(color) end
---@param from MvColor
---@param to MvColor
---@param amount number
---@return MvColorRGBA
function malvado.color_lerp(from, to, amount) end
---@param color MvColor
---@param amount number
---@return MvColorRGBA
function malvado.color_lighten(color, amount) end
---@param color MvColor
---@param amount number
---@return MvColorRGBA
function malvado.color_darken(color, amount) end
---@param color MvColor
---@return MvColorRGBA
function malvado.color_grayscale(color) end
---@param color MvColor
---@param alpha integer
---@return MvColorRGBA
function malvado.color_with_alpha(color, alpha) end
---@param colors MvColor[]
---@return MvPalette
function malvado.palette_create(colors) end
---@param palette MvPalette
---@return integer
function malvado.palette_size(palette) end
---@param palette MvPalette
---@param index integer
---@return MvColorRGBA
function malvado.palette_get(palette, index) end
---@param palette MvPalette
---@param index integer
---@param color MvColor
function malvado.palette_set(palette, index, color) end
---@param palette MvPalette
---@return MvColorRGBA[]
function malvado.palette_colors(palette) end
---@param palette MvPalette
---@return MvPalette
function malvado.palette_clone(palette) end
---@param palette MvPalette
---@param color MvColor
---@return integer
function malvado.palette_find(palette, color) end
---@param palette MvPalette
---@param options MvPaletteRotateOptions
function malvado.palette_rotate(palette, options) end

---@overload fun(path: string, format?: nil): string
---@overload fun(path: string, format: "json"): MvJsonValue
---@param path string
---@param format "json"
---@return MvJsonValue
function malvado.asset_read(path, format) end

---@class MvStorageEntry
---@field name string Immediate child name.
---@field kind "file"|"directory"
---@alias MvStorageEntries MvStorageEntry[]
---@class MvStorageNamespace
---@field dir fun(): string
---@field read (fun(path: string, format?: nil): string?)|(fun(path: string, format: "json"): MvJsonValue?)
---@field write (fun(path: string, bytes: string, format?: nil): boolean)|(fun(path: string, value: MvJsonValue?, format: "json"): boolean)
---@field exists fun(path: string): boolean
---@field delete fun(path: string): boolean
---@field list fun(path?: string): MvStorageEntries?
---@field mkdir fun(path: string): boolean
---@return string
function malvado.storage_dir() end
---@overload fun(path: string, format?: nil): string?
---@param path string
---@param format "json"
---@return MvJsonValue?
function malvado.storage_read(path, format) end
---@overload fun(path: string, bytes: string, format?: nil): boolean
---@param path string
---@param value MvJsonValue?
---@param format "json"
---@return boolean
function malvado.storage_write(path, value, format) end
---@param path string
---@return boolean
function malvado.storage_exists(path) end
---@param path string
---@return boolean True when a file was deleted.
function malvado.storage_delete(path) end
---@param path? string
---@return MvStorageEntries?
function malvado.storage_list(path) end
---@param path string
---@return boolean
function malvado.storage_mkdir(path) end

---@alias MvJsonValue table|string|number|boolean|userdata
---@class MvJsonEncodeOptions
---@field pretty boolean? Format with two-space indentation.
---@class MvJsonNamespace
---@field encode fun(value: MvJsonValue?, options?: MvJsonEncodeOptions): string
---@field decode fun(text: string): MvJsonValue
---@field array fun(table?: table): table
---@field NULL userdata

---@param value MvJsonValue?
---@param options? MvJsonEncodeOptions
---@return string
function malvado.json_encode(value, options) end
---@param text string
---@return MvJsonValue
function malvado.json_decode(text) end
---@param table? table
---@return table
function malvado.json_array(table) end

---@class MvPoint
---@field x number
---@field y number

---@param a number
---@param b number
---@param amount number
---@return number
function malvado.lerp(a, b, amount) end
---@param a number
---@param b number
---@param value number
---@return number
function malvado.inverse_lerp(a, b, value) end
---@param value number
---@param minimum number
---@param maximum number
---@return number
function malvado.clamp(value, minimum, maximum) end
---@param value number
---@param minimum number
---@param maximum number
---@return number
function malvado.wrap(value, minimum, maximum) end
---@param value number
---@param input_minimum number
---@param input_maximum number
---@param output_minimum number
---@param output_maximum number
---@return number
function malvado.remap(value, input_minimum, input_maximum, output_minimum, output_maximum) end
---@param value number
---@param target number
---@param maximum_delta number
---@return number
function malvado.approach(value, target, maximum_delta) end
---@param angle number
---@return number
function malvado.normalize_angle(angle) end
---@param from number
---@param to number
---@param amount number
---@return number
function malvado.lerp_angle(from, to, amount) end
---@param from number
---@param to number
---@return number
function malvado.angle_difference(from, to) end
---@param from number
---@param to number
---@param maximum_delta number
---@return number
function malvado.angle_towards(from, to, maximum_delta) end
---@param angle number
---@param distance number
---@return number dx
---@return number dy
function malvado.displacement(angle, distance) end
---@overload fun(distance: number, angle: number)
---@overload fun(handle: MvProcess, distance: number)
---@overload fun(handle: MvProcess, distance: number, angle: number)
---@param distance_or_handle number|MvProcess
function malvado.advance(distance_or_handle, ...) end
---@overload fun(handle: MvProcess, dx: number, dy: number)
---@param dx_or_handle number|MvProcess
---@param dy number
function malvado.move(dx_or_handle, dy, ...) end
---@overload fun(handle: MvProcess, target: MvProcess|MvPoint, maximum_delta: number)
---@param target MvProcess|MvPoint
---@param maximum_delta number
function malvado.move_towards(target, maximum_delta, ...) end
---@overload fun(handle: MvProcess, angle: number)
---@param angle_or_handle number|MvProcess
function malvado.turn(angle_or_handle, ...) end
---@overload fun(target: MvProcess|MvPoint, maximum_delta: number)
---@overload fun(handle: MvProcess, target: MvProcess|MvPoint)
---@overload fun(handle: MvProcess, target: MvProcess|MvPoint, maximum_delta: number)
---@param target MvProcess|MvPoint
function malvado.turn_towards(target, ...) end
---@overload fun(a: MvProcess|MvPoint, b: MvProcess|MvPoint):number
---@param target MvProcess|MvPoint
---@return number
function malvado.distance(target, ...) end
---@overload fun(a: MvProcess|MvPoint, b: MvProcess|MvPoint):number
---@param target MvProcess|MvPoint
---@return number
function malvado.angle_between(target, ...) end
---@overload fun(a: MvProcess|MvPoint, b: MvProcess|MvPoint):number, number
---@param target MvProcess|MvPoint
---@return number
---@return number
function malvado.direction(target, ...) end

---@param level MvLogLevel
---@param message string
function malvado.log(level, message) end
---@param level MvLogLevel
function malvado.set_log_level(level) end
---@return MvLogLevel
function malvado.log_level() end
---@return MvDebugStats
function malvado.debug_stats() end
---@param options MvDebugSetting
function malvado.set_debug(options) end
---@return MvDebugOptions
function malvado.debug_config() end

---Return a fresh, 1-indexed copy of this game's command-line arguments.
---Available during startup. The array is empty when no arguments were passed.
---@return string[] arguments
function malvado.game_args() end

---Spawn a process from a constructor with explicit fields and options.
---@param constructor MvProcessConstructor
---@param fields? table
---@param options? MvSpawnOptions
---@return MvProcess handle
function malvado.spawn(constructor, fields, options) end

---Find all live processes of one type.
---@param constructor MvProcessConstructor
---@return MvProcess[] handles
function malvado.find(constructor) end

---List direct children of a process.
---@param handle MvProcess
---@param options? MvTreeQueryOptions
---@return MvProcess[] children
function malvado.children(handle, options) end

---List all descendants of a process.
---@param handle MvProcess
---@param options? MvTreeQueryOptions
---@return MvProcess[] descendants
function malvado.descendants(handle, options) end

---Inspect every live process.
---@return MvSnapshot snapshot
function malvado.snapshot() end

---Yield the current process until the next tick.
---Must be called from the scheduled process coroutine.
function malvado.frame() end

---Send a signal: "sleep", "freeze", "wakeup" or "kill".
---Kill removes the process and its owned texts.
---@param handle MvProcess
---@overload fun(handle: MvProcess, signal: "kill"):boolean
---@param signal MvSignal
function malvado.signal(handle, signal) end

---Send a signal to a process tree.
---@param handle MvProcess
---@param signal MvSignal
---@param options? MvTreeSignalOptions
function malvado.signal_tree(handle, signal, options) end

---Set an integer priority. The one-argument form requires the scheduled process coroutine.
---@overload fun(priority: integer)
---@param handle MvProcess
---@param priority integer
function malvado.set_priority(handle, priority) end

---Read the scheduling priority of a process.
---@param handle MvProcess
---@return integer priority
function malvado.get_priority(handle) end

---Kill a process. With no handle, kill the currently scheduled process from its own coroutine.
---Self-kill stops the process immediately and does not return to it.
---@overload fun()
---@param handle MvProcess
---@return boolean killed Whether the target was live.
function malvado.kill(handle) end

---Check whether a process handle is still alive.
---@param handle MvProcess
---@return boolean alive
function malvado.alive(handle) end

---Kill a process and its whole tree.
---@param handle MvProcess
---@param options? MvTreeSignalOptions
function malvado.kill_tree(handle, options) end

---Read the same status string as `handle.status`, including "dead" after termination.
---@param handle MvProcess
---@return MvProcessStatusName status
function malvado.status(handle) end

---Queue a message for a process. The recipient can read it with `recv()`.
---@param handle MvProcess
---@param message any
function malvado.send(handle, message) end

---Remove and return the next queued message, or nil when the queue is empty. False is a valid message.
---With no argument, read from the currently scheduled process coroutine.
---@overload fun():any
---@param handle MvProcess
---@return any message
function malvado.recv(handle) end

---Run the game loop. Call once with the entry process.
---
---```lua
---start(function() Player {} end, {width = 640, height = 480})
---```
---@param body fun()
---@param options? MvStartOptions
function malvado.start(body, options) end

---Return a fresh table with the managed project's optional name, version and ID.
---Available before startup. A standalone game without managed metadata gets an empty table.
---@return MvGameInfo
function malvado.game_info() end

---@class MvGameNamespace
---@field info fun():MvGameInfo Return a fresh copy of the managed project identity.
---@field args fun():string[] Return a fresh copy of this game's command-line arguments.
---@field size fun():integer, integer Read the configured game canvas size. Requires startup; returns the virtual size in headless mode.
---@type MvGameNamespace
malvado.game = {}

---Set the default cadence for future Lua processes in the running game.
---Existing processes keep their current cadence.
---@param fps integer Activations per 60 eligible logical ticks (0..60). Both 0 and 60 run every tick.
function malvado.set_fps(fps) end

---Create a rectangle process graphic.
---@param options MvRectOptions
---@return MvGraphic
function malvado.rect(options) end

---Create a circle process graphic.
---@param options MvCircleOptions
---@return MvGraphic
function malvado.circle(options) end

---Create a fixed screen-space clip for a process.
---@param options MvRegionOptions
---@return MvRegion
function malvado.region(options) end

---Create an absolute offset that is subtracted from one process's drawing.
---@param x number
---@param y number
---@return MvScroll
function malvado.scroll(x, y) end

---Check whether two axis-aligned rectangles overlap.
---@param a MvWorldRect
---@param b MvWorldRect
---@return boolean overlaps
function malvado.rect_overlaps(a, b) end

---Check whether a rectangle contains a point.
---@param rect MvWorldRect
---@param x number
---@param y number
---@return boolean contains
function malvado.rect_contains(rect, x, y) end

---Create a managed explicit camera. An empty table selects (0, 0) and the full logical window.
---@param options MvCameraCreateOptions
---@return MvCamera camera
function malvado.camera_create(options) end

---Position the main camera: `camera_set(x, y)`.
---Position an explicit camera: `camera_set(camera, x, y)`.
---@overload fun(x: number, y: number)
---@param camera MvCamera
---@param x number
---@param y number
function malvado.camera_set(camera, x, y) end

---Move the main camera: `camera_move(dx, dy)`.
---Move an explicit camera: `camera_move(camera, dx, dy)`.
---@overload fun(dx: number, dy: number)
---@param camera MvCamera
---@param dx number
---@param dy number
function malvado.camera_move(camera, dx, dy) end

---Follow a live process with the main camera, or with an explicit camera.
---@overload fun(camera: MvCamera, target: MvProcess)
---@param target MvProcess
function malvado.camera_follow(target) end

---Read a camera position. Without arguments, reads the main camera.
---@param camera? MvCamera
---@return number x
---@return number y
function malvado.camera_position(camera) end

---Close an explicit camera. Repeated calls for the same camera are safe.
---@param camera MvCamera
function malvado.camera_destroy(camera) end

---Set finite uniform camera zoom in 1/1024..1024. Does not cancel following.
---@overload fun(zoom: number)
---@param camera MvCamera
---@param zoom number
function malvado.camera_set_zoom(camera, zoom) end

---Read effective camera zoom. Without arguments, reads the main camera.
---@param camera? MvCamera
---@return number zoom
function malvado.camera_zoom(camera) end

---Convert logical screen coordinates to world coordinates without clipping or local scroll.
---@overload fun(x: number, y: number):number, number
---@param camera MvCamera
---@param x number
---@param y number
---@return number world_x
---@return number world_y
function malvado.camera_to_world(camera, x, y) end

---Convert world coordinates to logical screen coordinates without clipping or local scroll.
---@overload fun(x: number, y: number):number, number
---@param camera MvCamera
---@param x number
---@param y number
---@return number screen_x
---@return number screen_y
function malvado.camera_to_screen(camera, x, y) end

---Create a static collision world.
---@return MvCollisionWorld world
function malvado.world_create() end

---@type fun(shape: MvCollisionShape, point: MvCollisionPoint, transform?: MvCollisionTransform):boolean
function malvado.collision_contains(shape, point, transform) end
---@type fun(shape: MvCollisionShape, from: MvCollisionPoint, to: MvCollisionPoint, transform?: MvCollisionTransform):MvRayHit?
function malvado.collision_raycast(shape, from, to, transform) end
---@type fun(shape: MvCollisionShape, options?: MvProcessQueryOptions):MvProcess[]
function malvado.process_query(shape, options) end
---@type fun(from: MvCollisionPoint, to: MvCollisionPoint, options?: MvProcessRayFilter):MvProcessRayHit?
function malvado.process_raycast(from, to, options) end
---@type fun(world: MvCollisionWorld, from: MvCollisionPoint, to: MvCollisionPoint):MvWorldRayHit?
function malvado.world_raycast(world, from, to) end
---@type fun(world: MvCollisionWorld, shape: MvCollisionShape, transform?: MvCollisionTransform):integer[]
function malvado.world_overlap_all(world, shape, transform) end
---@type fun(world: MvCollisionWorld, id: integer):MvWorldRect?
function malvado.world_get_rect(world, id) end
---@type fun(world: MvCollisionWorld, id: integer, options: MvWorldRectUpdate)
function malvado.world_update_rect(world, id, options) end
---@type fun(world: MvCollisionWorld, id: integer):boolean
function malvado.world_remove_rect(world, id) end
---@type fun(world: MvCollisionWorld):MvWorldRectEntry[]
function malvado.world_rects(world) end

---Add a rectangle to the world and return its ID.
---@param world MvCollisionWorld
---@param rect MvWorldRect
---@return integer id
function malvado.world_add_rect(world, rect) end

---Return the first overlapping rectangle ID, or nil.
---@param world MvCollisionWorld
---@param shape MvCollisionShape
---@param transform? MvCollisionTransform
---@return integer|nil id
function malvado.world_overlap(world, shape, transform) end

---Sweep a shape through the world without moving it.
---@param world MvCollisionWorld
---@param shape MvCollisionShape
---@param options MvWorldSweepOptions
---@return MvSweepResult result
function malvado.world_sweep(world, shape, options) end

---Test a live process collider at its current or hypothetical position.
---The contextual form uses the scheduled process and its `world` field.
---@overload fun(options?: MvWorldCollisionOptions):integer|nil
---@param world MvCollisionWorld
---@param process MvProcess
---@param options? MvWorldCollisionOptions
---@return integer|nil id
function malvado.world_collision(world, process, options) end

---Move the current process through the world selected by its `world` field
---and report the collision result.
---@overload fun(world: MvCollisionWorld, process: MvProcess, dx: number, dy: number):MvMoveResult
---@param dx number
---@param dy number
---@return MvMoveResult result
function malvado.world_move(dx, dy) end

---Load an image, atlas, FPG or Aseprite export from a path.
---
---```lua
---local image = load_asset("assets/logo.png")
---local atlas = load_asset("assets/sheet.json")
---```
---The `format` option selects the loader. With `pivot` the asset must be a PNG
---image. Without options the format is detected from the file.
---@overload fun(path: string, options: MvLoadAssetPivotOptions):MvImage
---@overload fun(path: string, options: {format: "png"}):MvImage
---@overload fun(path: string, options: {format: "fpg"}):MvFpg
---@overload fun(path: string, options: {format: "fpg-manifest"}):MvFpgManifest
---@overload fun(path: string, options: {format: "atlas"|"aseprite"}):MvAtlas
---@param path string
---@param options? MvLoadAssetOptions
---@return MvImage|MvAtlas|MvFpg|MvFpgManifest
function malvado.load_asset(path, options) end

---Set the asset directory relative to the game directory. Use nil or "." to reset.
---@param path? string
function malvado.set_assets_dir(path) end

---Return the current absolute asset directory.
---@return string directory
function malvado.get_assets_dir() end

---Load a PNG image. Requires an open window.
---@param path string
---@param options? MvLoadImageOptions
---@return MvImage image
function malvado.load_image(path, options) end

---Load a PNG as an indexed image using the supplied source palette. Requires an open window.
---@param path string Asset path to a PNG.
---@param source MvPalette Original colors used by the PNG.
---@return MvImage image
function malvado.load_indexed_image(path, source) end

---Read an image size in pixels.
---@param image MvImage
---@return integer width
---@return integer height
function malvado.image_size(image) end

---Create a mutable image. Requires an open window.
---@param width integer Width in 1..8192.
---@param height integer Height in 1..8192.
---@param color? MvColor Initial color. Default: TRANSPARENT.
---@return MvImage image
function malvado.image_create(width, height, color) end

---Copy an image to a new mutable image.
---@param image MvImage
---@return MvImage copy
function malvado.image_clone(image) end

---Copy a region to a new mutable image.
---@param image MvImage
---@param region MvImageSource
---@return MvImage copy
function malvado.image_crop(image, region) end

---Check if the pixels of an image can change.
---@param image MvImage
---@return boolean
function malvado.image_is_mutable(image) end

---Read one pixel of a mutable image. Coordinates start at zero.
---@param image MvImage
---@param x integer
---@param y integer
---@return MvColorRGBA color
function malvado.image_get_pixel(image, x, y) end

---Replace one pixel of a mutable image. Coordinates start at zero.
---@param image MvImage
---@param x integer
---@param y integer
---@param color MvColor
function malvado.image_set_pixel(image, x, y, color) end

---Replace all pixels of a mutable image.
---@param image MvImage
---@param color? MvColor Default: TRANSPARENT.
function malvado.image_clear(image, color) end

---Replace the pixels of a region, including alpha.
---@param image MvImage
---@param color MvColor
---@param region MvImageSource
function malvado.image_fill(image, color, region) end

---Read packed RGBA bytes, one row after another from the top.
---@param image MvImage
---@param region? MvImageSource Default: the whole image.
---@return string pixels
function malvado.image_get_pixels(image, region) end

---Replace packed RGBA bytes. The string must have width * height * 4 bytes.
---@param image MvImage
---@param pixels string
---@param region? MvImageSource Default: the whole image.
function malvado.image_set_pixels(image, pixels, region) end

---Copy pixels to a mutable image. Pixels outside the destination are skipped.
---@param destination MvImage
---@param source MvImage
---@param options? MvImageBlitOptions
function malvado.image_blit(destination, source, options) end

---Return the image as encoded bytes. This function does not write files.
---@param image MvImage
---@param format "png"
---@return string bytes
function malvado.image_encode(image, format) end

---Write the image to a PNG file. Relative paths use the current working directory.
---@param image MvImage
---@param path string Path that ends in .png.
---@return true
function malvado.image_save(image, path) end

---Queue an image draw until the process next activates.
---Must be called inside a process.
---@param options MvDrawImageOptions
function malvado.draw_image(options) end

---Parse a sprite atlas from an image and its JSON metadata.
---@param image MvImage
---@param json string
---@return MvAtlas atlas
function malvado.parse_atlas(image, json) end

---Parse a sprite atlas from an Aseprite JSON export.
---@param image MvImage
---@param json string
---@return MvAtlas atlas
function malvado.parse_aseprite(image, json) end

---Read an independent sprite metadata table. Returns nil when missing.
---@param atlas MvAtlas
---@param id_or_name integer|string Exact sprite name or positive ID.
---@return MvSpriteInfo|nil info
function malvado.atlas_sprite_info(atlas, id_or_name) end

---Find the sprite ID for an atlas sprite name. Returns nil when missing.
---@param atlas MvAtlas
---@param name string
---@return integer|nil id
function malvado.atlas_sprite_id(atlas, name) end

---Compute the atlas animation frame for an elapsed time in milliseconds.
---@param atlas MvAtlas
---@param name string
---@param elapsed_ms number Finite milliseconds from 0 to 1e12.
---@param options? MvNamedAnimationOptions
---@return integer sprite_id
function malvado.atlas_animation_frame(atlas, name, elapsed_ms, options) end

---Read the imported color of an atlas animation tag. Returns nil when missing.
---@param atlas MvAtlas
---@param name string
---@return integer[]|nil color
function malvado.atlas_animation_color(atlas, name) end

---Read the transparent pivot color of an atlas. Returns nil when missing.
---@param atlas MvAtlas
---@return integer[]|nil color
function malvado.atlas_pivot_color(atlas) end

---Read the imported repeat count of an atlas animation tag. Returns nil when missing.
---@param atlas MvAtlas
---@param name string
---@return integer|nil repeats
function malvado.atlas_animation_repeats(atlas, name) end

---Queue an atlas sprite draw with its metadata pivot until the process next activates.
---Must be called inside a process.
---@param options MvDrawSpriteOptions
function malvado.draw_sprite(options) end

---Select a static graphic to assign to `self.graph`. With one argument, the
---graphic comes from the current process's `file` field.
---@overload fun(id_or_name: integer|string):MvGraphic
---@overload fun(library: MvAtlas, id_or_name: integer|string):MvGraphic
---@param library MvFpg|MvFpgManifest
---@param id integer
---@return MvGraphic
function malvado.graph(library, id) end
malvado.graphics.graph = malvado.graph

---Create an animation descriptor from an atlas animation or a frame list.
---
---```lua
---self.graph = animation(atlas, "walk")
---self.graph = animation("walk")        -- uses the process's `file` field
---self.graph = animation({1, 2, 3}, {fps = 12})
---```
---@overload fun(name: string, options?: MvNamedAnimationOptions):MvAnimation
---@overload fun(library: MvAtlas, name: string, options?: MvNamedAnimationOptions):MvAnimation
---@overload fun(library: MvGraphicLibrary, sequence: integer[], options?: MvAnimationOptions):MvAnimation
---@param sequence integer[]
---@param options? MvAnimationOptions
---@return MvAnimation
function malvado.animation(sequence, options) end

malvado.graphics.animation = malvado.animation

---Sample a reusable animation descriptor at a time in milliseconds.
---This does not change any process playback clock.
---@param animation MvAnimation
---@param elapsed_ms number
---@return MvGraphic graphic
function malvado.animation_sample(animation, elapsed_ms) end

---Read elapsed playback in milliseconds. Returns nil without an active animation.
---The no-argument form requires the currently scheduled process coroutine.
---@overload fun():number|nil
---@param handle MvProcess
---@return number|nil elapsed_ms
function malvado.animation_elapsed(handle) end

---Check whether a non-looping animation has played through its final frame.
---The no-argument form requires the currently scheduled process coroutine.
---@overload fun():boolean
---@param handle MvProcess
---@return boolean finished
function malvado.animation_finished(handle) end

---Return the number of sprites.
---@param fpg MvFpg
---@return integer count
function malvado.fpg_count(fpg) end

---Return the sprite ID at a one-based index, or nil.
---@param fpg MvFpg
---@param index integer
---@return integer|nil id
function malvado.fpg_id_at(fpg, index) end

---Return the 768 original six-bit RGB bytes.
---@param fpg MvFpg
---@return string palette
function malvado.fpg_palette(fpg) end

---Return the 576 original gamma bytes.
---@param fpg MvFpg
---@return string gamma
function malvado.fpg_gamma(fpg) end

---Read a sprite entry, or return nil if it is missing.
---@param fpg MvFpg
---@param id integer
---@return MvFpgSprite|nil sprite
function malvado.fpg_sprite(fpg, id) end

---Read a zero-based control point, or return nil if it is missing.
---@param fpg MvFpg
---@param id integer
---@param index integer
---@return MvFpgPoint|nil point
function malvado.fpg_point(fpg, id, index) end

---Return RGBA bytes, or nil if the sprite is missing.
---@param fpg MvFpg
---@param id integer
---@param options? MvFpgConversionOptions
---@return string|nil bytes
function malvado.fpg_rgba(fpg, id, options) end

---Create an independent image in an open window, or return nil if the sprite is missing.
---@param fpg MvFpg
---@param id integer
---@param options? MvFpgConversionOptions
---@return MvImage|nil image
function malvado.fpg_image(fpg, id, options) end

---Encode an indexed PNG, or return nil if the sprite is missing.
---@param fpg MvFpg
---@param id integer
---@param options? MvFpgConversionOptions
---@return string|nil bytes
function malvado.fpg_png(fpg, id, options) end

---Encode the sprite metadata as a JSON manifest.
---@param fpg MvFpg
---@param options? MvFpgConversionOptions
---@return string json
function malvado.fpg_json(fpg, options) end

---Return the number of sprites.
---@param manifest MvFpgManifest
---@return integer count
function malvado.manifest_count(manifest) end

---Return the sprite ID at a one-based index, or nil.
---@param manifest MvFpgManifest
---@param index integer
---@return integer|nil id
function malvado.manifest_id_at(manifest, index) end

---Return the 768 original six-bit RGB bytes.
---@param manifest MvFpgManifest
---@return string palette
function malvado.manifest_palette(manifest) end

---Return the 576 original gamma bytes.
---@param manifest MvFpgManifest
---@return string gamma
function malvado.manifest_gamma(manifest) end

---Read a sprite entry, or return nil if it is missing.
---@param manifest MvFpgManifest
---@param id integer
---@return MvManifestSprite|nil sprite
function malvado.manifest_sprite(manifest, id) end

---Read a zero-based control point, or return nil if it is missing.
---@param manifest MvFpgManifest
---@param id integer
---@param index integer
---@return MvFpgPoint|nil point
function malvado.manifest_point(manifest, id, index) end

---Read the palette index zero transparency flag.
---@param manifest MvFpgManifest
---@return boolean transparent_zero
function malvado.manifest_transparent_zero(manifest) end

---Load a legacy FPG sheet from a directory or sheet image.
---@param path string
---@param kind? "directory"|"image"
---@param rows? integer Required for "image".
---@param columns? integer Required for "image".
---@return userdata legacy_sheet
function malvado.legacy_fpg(path, kind, rows, columns) end

---Create the built-in font descriptor with a default size.
---
---```lua
---local f = font {size = 50}
---```
---@param options MvFontOptions
---@return MvFont font
function malvado.font(options) end

---Load a TTF/OTF font file. Requires an open window.
---
---```lua
---local f = load_font {path = "arcade.ttf", size = 24, extra_glyphs = "ΩЖ"}
---```
---@param options MvLoadFontOptions
---@return MvFont font
function malvado.load_font(options) end

---Create persistent text owned by the current process.
---
---The text stays visible until it is deleted with `delete_text` or until its
---owning process terminates or is killed. Returns a numeric text ID.
---Per-text `color` and `size` are independent of other texts sharing the font.
---
---```lua
---local title = write {
---  font = f,
---  text = "Welcome 2 Malvado!",
---  x = 400, y = 300,
---  align = TEXT_ALIGN_CENTER,
---  color = {255, 255, 255, 255},
---  size = 50,
---}
---```
---@param options MvWriteOptions
---@return integer id
function malvado.write(options) end

---Change a persistent text partially. Only provided fields change.
---The text ID and its process owner stay the same. Invalid input changes nothing.
---
---```lua
---change_text(id, {text = "New message!", color = {255, 0, 0, 180}})
---```
---@param id integer
---@param options MvChangeTextOptions
function malvado.change_text(id, options) end

---Delete a persistent text immediately. Also removed automatically when its
---owning process terminates or is killed.
---@param id integer
function malvado.delete_text(id) end

---Measure text in pixels without drawing it.
---
---Measure arbitrary text with a font: `text_size(f, "Hello!")`.
---Measure a persistent text with its effective style: `text_size(id)`.
---Returns width and height. Empty text measures (0, 0). The headless backend
---cannot measure and returns (0, 0).
---@overload fun(font: MvFont, text: string):integer, integer
---@overload fun(id: integer):integer, integer
function malvado.text_size(font, text) end

---Queue immediate text until the process next runs.
---The optional alignment anchors the measured width at x. Style is copied.
---No persistent text object is created. Must be called inside a process.
---
---```lua
---draw_text {text = "Hello!", x = 40, y = 40, size = 24}
---```
---@param options MvDrawTextOptions
function malvado.draw_text(options) end

---Set the shared default color for the `draw_*` shapes.
---@param color MvColor
function malvado.set_color(color) end

---Set the background color. The background is always opaque; the color's
---alpha channel is ignored.
---@param color MvColor
function malvado.clear_screen(color) end

---Queue a fade to a color. The duration defaults to 250 ms and rounds up to a simulation tick.
---
---```lua
---fade_to {color = {0, 0, 0, 255}, duration_ms = 500}
---```
---@param options {color: MvColor, duration_ms?: number}
function malvado.fade_to(options) end

---Queue a fade to opaque black.
---@param duration_ms? number Default 250 ms.
function malvado.fade_off(duration_ms) end

---Queue a fade to transparent black.
---@param duration_ms? number Default 250 ms.
function malvado.fade_on(duration_ms) end

---Check whether a fade is running or queued.
---@return boolean active
function malvado.fade_active() end

---Read the current fade color.
---@return MvColorRGBA color
function malvado.fade_color() end

---Queue a filled or outlined rectangle until the process next runs.
---@param options MvDrawRectOptions
function malvado.draw_rect(options) end

---Queue a filled or outlined circle until the process next runs.
---@param options MvDrawCircleOptions
function malvado.draw_circle(options) end

---Queue a line until the process next runs.
---@param options MvDrawLineOptions
function malvado.draw_line(options) end

---Queue one world pixel until the process next runs.
---@param options MvDrawPointOptions
function malvado.draw_point(options) end

---Queue a filled or outlined triangle until the process next runs.
---@param options MvDrawTriangleOptions
function malvado.draw_triangle(options) end

---Queue a filled or outlined ellipse until the process next runs.
---@param options MvDrawEllipseOptions
function malvado.draw_ellipse(options) end

---Queue a filled or outlined polygon until the process next runs.
---@param options MvDrawPolygonOptions
function malvado.draw_polygon(options) end

---Queue connected lines until the process next runs. They can cross.
---@param options MvDrawPolylineOptions
function malvado.draw_polyline(options) end

---Queue a curved line around a center until the process next runs.
---@param options MvDrawArcOptions
function malvado.draw_arc(options) end

---Queue a filled or outlined circle sector until the process next runs.
---@param options MvDrawSectorOptions
function malvado.draw_sector(options) end

---Queue a Bezier curve until the process next runs.
---@param options MvDrawBezierOptions
function malvado.draw_bezier(options) end

---Set the window title.
---@param title string
function malvado.set_title(title) end

---Request a window size during a running game. In headless mode, update the virtual size.
---@param width integer Positive logical width in C int range.
---@param height integer Positive logical height in C int range.
function malvado.set_window_size(width, height) end

---Read the current size in logical pixels once startup begins. In headless mode, return the virtual size.
---@return integer width
---@return integer height
function malvado.window_size() end
--- True for a logical window-size change committed to the current tick.
function malvado.window_resized() end
--- Read the signed logical desktop position of a desktop GLFW window.
function malvado.window_position() end
--- Request a signed logical desktop position.
function malvado.set_window_position(x, y) end
--- Request centering in the monitor work area.
function malvado.window_center() end
--- Request minimization.
function malvado.window_minimize() end
--- Request maximization.
function malvado.window_maximize() end
--- Restore a minimized or maximized window.
function malvado.window_restore() end
--- Return "normal", "minimized", or "maximized".
function malvado.window_state() end
--- Return whether the window has focus.
function malvado.window_focused() end

---Read the configured game canvas size; returns the window size if unconfigured.
---@return integer width
---@return integer height
function malvado.game_size() end

---Convert window-relative logical pixels to game coordinates. Returns nil,nil in bars.
---@param x number
---@param y number
---@return number|nil game_x
---@return number|nil game_y
function malvado.window_to_game(x, y) end

---Read the pointer position in game coordinates. Returns nil in bars or when unavailable.
---@return number|nil game_x
---@return number|nil game_y
function malvado.mouse_game_position() end

---@param mode MvWindowMode
function malvado.set_window_mode(mode) end

---@return MvWindowMode mode
function malvado.window_mode() end

---Read the monotonic clock in seconds for elapsed wall time.
---@return number seconds
function malvado.time_seconds() end

---@class MvTimeNamespace
---@field game_ms fun():number
---@field ticks fun():integer
---@field ms fun():number
---@field seconds fun():number

---@class MvTimer
---@field elapsed fun(self: MvTimer):number
---@field remaining fun(self: MvTimer):number
---@field finished fun(self: MvTimer):boolean
---@field reset fun(self: MvTimer, milliseconds?: number) Omit the duration or pass nil to reuse it.
---@field pause fun(self: MvTimer)
---@field resume fun(self: MvTimer)
---@field paused fun(self: MvTimer):boolean

---@class MvTimerNamespace
---@field create fun(milliseconds: number):MvTimer
---@field elapsed fun(timer: MvTimer):number
---@field remaining fun(timer: MvTimer):number
---@field finished fun(timer: MvTimer):boolean
---@field reset fun(timer: MvTimer, milliseconds?: number) Omit the duration or pass nil to reuse it.
---@field pause fun(timer: MvTimer)
---@field resume fun(timer: MvTimer)
---@field paused fun(timer: MvTimer):boolean

---@return integer
function malvado.game_ticks() end
---@return number
function malvado.game_time_ms() end
---@return number
function malvado.time_ms() end
---@param milliseconds number
function malvado.wait(milliseconds) end
---@param milliseconds number
---@return MvTimer
function malvado.timer_create(milliseconds) end
---@param timer MvTimer
---@return number
function malvado.timer_elapsed(timer) end
---@param timer MvTimer
---@return number
function malvado.timer_remaining(timer) end
---@param timer MvTimer
---@return boolean
function malvado.timer_finished(timer) end
---@param timer MvTimer
---@param milliseconds? number Omit the duration or pass nil to reuse it.
function malvado.timer_reset(timer, milliseconds) end
---@param timer MvTimer
function malvado.timer_pause(timer) end
---@param timer MvTimer
function malvado.timer_resume(timer) end
---@param timer MvTimer
---@return boolean
function malvado.timer_paused(timer) end

---Return a pseudorandom integer in [min, max] from Lua's shared generator.
---@param min integer
---@param max integer
---@return integer value
function malvado.rand(min, max) end

---Reseed the generator shared by `rand` and `math.random`.
---With no arguments, generate a seed automatically. Both forms return no values.
---@overload fun()
---@param seed integer Seed for a repeatable sequence.
function malvado.rand_seed(seed) end

---Check whether a key is currently down.
---@param name MvKey
---@return boolean down
function malvado.key(name) end

---Check whether a key was pressed in the current tick.
---@param name MvKey
---@return boolean pressed
function malvado.key_pressed(name) end

---Check whether a key was released in the current tick.
---@param name MvKey
---@return boolean released
function malvado.key_released(name) end

---Read the mouse position in pixels.
---@return integer x
---@return integer y
function malvado.mouse_position() end

---Check whether a mouse button is currently down.
---@param button MvMouseButton
---@return boolean down
function malvado.mouse_button(button) end

---Check whether the button was pressed in the current tick. Reads are non-consuming.
---@param button MvMouseButton
---@return boolean pressed
function malvado.mouse_pressed(button) end

---Check whether the button was released in the current tick. Reads are non-consuming.
---@param button MvMouseButton
---@return boolean released
function malvado.mouse_released(button) end

---Check whether a controller is connected in a slot (0..3).
---@param slot integer
---@return boolean connected
function malvado.pad_connected(slot) end

---Check whether a controller button is down.
---@param slot integer
---@param name MvPadButton
---@return boolean down
function malvado.pad_button(slot, name) end

---Check whether the button was pressed in the current tick. Reads are non-consuming.
---@param slot integer
---@param name MvPadButton
---@return boolean pressed
function malvado.pad_pressed(slot, name) end

---Check whether the button was released in the current tick. Reads are non-consuming.
---@param slot integer
---@param name MvPadButton
---@return boolean released
function malvado.pad_released(slot, name) end

---Read a controller axis value.
---@param slot integer
---@param name MvPadAxis
---@return number value
function malvado.pad_axis(slot, name) end

---Consume one typed character from the shared queue. Returns nil when the queue is empty.
---@return string|nil character
function malvado.text_input_next() end

---Show or hide the on-screen keyboard (Android).
---@param enabled boolean
---@return boolean toggled
function malvado.text_input_set_keyboard(enabled) end

---Load a reusable WAV sample. Opens the audio device when needed.
---@param path string
---@return MvSound sound
function malvado.load_sound(path) end

---Start an independent voice. Returns nil when all voice slots are in use.
---@param sound MvSound
---@param options? MvSoundPlayOptions
---@return MvVoice|nil voice
function malvado.play_sound(sound, options) end

---Stop a voice and release its playback resources. Safe to repeat.
---@param voice MvVoice
function malvado.stop_sound(voice) end

---Pause a voice. Raises an error after the voice has finished.
---@param voice MvVoice
function malvado.pause_sound(voice) end

---Resume a paused voice. Raises an error after the voice has finished.
---@param voice MvVoice
function malvado.resume_sound(voice) end

---Check whether a voice is playing. Returns false while paused or after it finishes.
---@param voice MvVoice
---@return boolean playing
function malvado.sound_playing(voice) end

---Set the voice volume (0..1). Raises an error after the voice has finished.
---@param voice MvVoice
---@param volume number
function malvado.sound_volume(voice, volume) end

---Load a music stream.
---@param path string
---@param options? MvMusicLoadOptions
---@return MvMusic music
function malvado.load_music(path, options) end

---Check whether music is playing.
---@param music MvMusic
---@return boolean playing
function malvado.music_playing(music) end

---Set the music volume (0..1).
---@param music MvMusic
---@param volume number
function malvado.music_volume(music, volume) end

---Play a music stream.
---@param music MvMusic
function malvado.play_music(music) end

---Advance the music stream (manual mode).
---@param music MvMusic
function malvado.update_music(music) end

---Stop a music stream.
---@param music MvMusic
function malvado.stop_music(music) end

---Pause a music stream.
---@param music MvMusic
function malvado.pause_music(music) end

---Resume a paused music stream.
---@param music MvMusic
function malvado.resume_music(music) end

---Install every module function as a global. Optional convenience for
---DIV-style code. Errors when a global already holds a different value.
---
---```lua
---require("malvado").import_globals()
---write { ... }
---```
function malvado.import_globals() end

malvado.KEY_A = "a"
malvado.KEY_B = "b"
malvado.KEY_C = "c"
malvado.KEY_D = "d"
malvado.KEY_E = "e"
malvado.KEY_F = "f"
malvado.KEY_G = "g"
malvado.KEY_H = "h"
malvado.KEY_I = "i"
malvado.KEY_J = "j"
malvado.KEY_K = "k"
malvado.KEY_L = "l"
malvado.KEY_M = "m"
malvado.KEY_N = "n"
malvado.KEY_O = "o"
malvado.KEY_P = "p"
malvado.KEY_Q = "q"
malvado.KEY_R = "r"
malvado.KEY_S = "s"
malvado.KEY_T = "t"
malvado.KEY_U = "u"
malvado.KEY_V = "v"
malvado.KEY_W = "w"
malvado.KEY_X = "x"
malvado.KEY_Y = "y"
malvado.KEY_Z = "z"
malvado.KEY_0 = "0"
malvado.KEY_1 = "1"
malvado.KEY_2 = "2"
malvado.KEY_3 = "3"
malvado.KEY_4 = "4"
malvado.KEY_5 = "5"
malvado.KEY_6 = "6"
malvado.KEY_7 = "7"
malvado.KEY_8 = "8"
malvado.KEY_9 = "9"
malvado.KEY_ESCAPE = "escape"
malvado.KEY_SPACE = "space"
malvado.KEY_LEFT = "left"
malvado.KEY_RIGHT = "right"
malvado.KEY_UP = "up"
malvado.KEY_DOWN = "down"
malvado.KEY_ENTER = "enter"
malvado.KEY_TAB = "tab"
malvado.KEY_BACKSPACE = "backspace"
malvado.MOUSE_LEFT = "left"
malvado.MOUSE_MIDDLE = "middle"
malvado.MOUSE_RIGHT = "right"
malvado.PAD_A = "a"
malvado.PAD_B = "b"
malvado.PAD_X = "x"
malvado.PAD_Y = "y"
malvado.PAD_UP = "up"
malvado.PAD_DOWN = "down"
malvado.PAD_LEFT = "left"
malvado.PAD_RIGHT = "right"
malvado.PAD_LB = "lb"
malvado.PAD_RB = "rb"
malvado.PAD_BACK = "back"
malvado.PAD_START = "start"
malvado.PAD_LEFT_X = "left_x"
malvado.PAD_LEFT_Y = "left_y"
malvado.PAD_RIGHT_X = "right_x"
malvado.PAD_RIGHT_Y = "right_y"
malvado.PAD_LEFT_TRIGGER = "left_trigger"
malvado.PAD_RIGHT_TRIGGER = "right_trigger"
malvado.SIGNAL_SLEEP = "sleep"
malvado.SIGNAL_FREEZE = "freeze"
malvado.SIGNAL_WAKEUP = "wakeup"
malvado.SIGNAL_KILL = "kill"
malvado.STATUS_RUNNING = "running"
malvado.STATUS_SLEEPING = "sleeping"
malvado.STATUS_FROZEN = "frozen"
malvado.STATUS_DEAD = "dead"
malvado.TEXT_ALIGN_LEFT = "left"
malvado.TEXT_ALIGN_CENTER = "center"
malvado.TEXT_ALIGN_RIGHT = "right"

return malvado
