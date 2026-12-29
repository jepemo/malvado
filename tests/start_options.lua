-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
assert(mv.MV_DEBUG_DEFAULT == nil and mv.MV_DEBUG_FPS == nil)
local function resize_error(parameter, ...)
  local ok, message = pcall(mv.set_window_size, ...)
  assert(not ok and message:find(parameter, 1, true), message)
end
resize_error("requires a running game", 320, 240)
local init = function() end
assert(not pcall(mv.start, init, true))
assert(not pcall(mv.start, init, "options"))
assert(not pcall(mv.start, init, {width = 0}))
assert(not pcall(mv.start, init, {width = 4294967297}))
assert(not pcall(mv.start, init, {height = 4294967297}))
assert(not pcall(mv.start, init, {game_width = 320}))
assert(not pcall(mv.start, init, {game_height = 200}))
assert(not pcall(mv.start, init, {game_width = 4097, game_height = 1}))
assert(not pcall(mv.start, init, {game_width = 4096, game_height = 1025}))
assert(not pcall(mv.start, init, {scale_mode = "smooth"}))
assert(not pcall(mv.start, init, {scale_mode = mv.SCALE_FIT}))
assert(mv.window_to_game(0, 0) == nil)
assert(mv.mouse_game_position() == nil)
assert(mv.input.mouse_game_position() == nil)
assert(not pcall(mv.start, init, {width = "320"}))
assert(not pcall(mv.start, init, {title = 5}))
assert(not pcall(mv.start, init, {title = "a\0b"}))
assert(not pcall(mv.start, init, {unknown = true}))
assert(not pcall(mv.start, init, {window_mode = "invalid"}))
assert(not pcall(mv.start, init, {window_mode = "windowed\0bad"}))
assert(not pcall(mv.start, init, {resizable = "false"}))
assert(not pcall(mv.start, init, {resizable = 0}))
assert(not pcall(mv.start, init, {debug = {fps = 1}}))
assert(not pcall(mv.start, init, {debug = {fps = true, unknown = true}}))
assert(not pcall(mv.start, init, {debug = {unknown = true}}))
assert(not pcall(mv.start, init, {debug = {["fps\0x"] = true}}))
assert(not pcall(mv.start, init, {debug = "true"}))
assert(not pcall(mv.start, init, setmetatable({}, {})))
assert(mv.WINDOW_MODE_WINDOWED == "windowed" and mv.WINDOW_MODE_BORDERLESS == "borderless" and
  mv.WINDOW_MODE_FULLSCREEN == "fullscreen")
assert(mv.SCALE_INTEGER == "integer" and mv.SCALE_FIT == "fit")
assert(type(mv.window.set_mode) == "function" and type(mv.window.mode) == "function" and
  type(mv.window.set_title) == "function" and type(mv.window.size) == "function" and
  type(mv.window.set_size) == "function" and type(mv.window.position) == "function" and
  type(mv.window.set_position) == "function" and type(mv.window.center) == "function" and
  type(mv.window.minimize) == "function" and type(mv.window.maximize) == "function" and
  type(mv.window.restore) == "function" and type(mv.window.state) == "function" and
  type(mv.window.focused) == "function" and type(mv.window.resized) == "function")
assert(not pcall(mv.start, init, {window_mode = mv.WINDOW_MODE_BORDERLESS}))
local android = os.getenv("MALVADO_TEST_ANDROID") == "1"
local function unexpected_init() error("unexpected initializer") end
if android then
  local ok, message = pcall(mv.start, unexpected_init, {
    width = 320, height = 240, game_width = 160, game_height = 120,
  })
  assert(not ok and message:find("virtual game resolution is not supported on Android", 1, true), message)
end
for _, value in ipairs({false, "30", 30.5, -1, 61}) do
  local ok, err = pcall(mv.start, unexpected_init, {fps = value})
  assert(not ok and err:find("game fps must be an integer", 1, true))
end
local function expect_size(width, height)
  local w, h = mv.window_size()
  assert(w == width and h == height)
end
local function expect_game_size(width, height)
  local w, h = mv.game_size()
  assert(w == width and h == height)
end
local calls = 0
local resize_observer_calls = 0
local standard_debug = debug
local options = {width = 320, height = 240, debug = true}
if not android then
  options.game_width, options.game_height, options.scale_mode = 160, 120, mv.SCALE_FIT
end
local Resize = mv.process(function()
  expect_size(360, 270)
  assert(mv.window_resized() and mv.window_resized())
  mv.set_window_size(360, 270)
  mv.frame()
  assert(not mv.window_resized())
  mv.set_window_size(640, 480)
  assert(not mv.window_resized())
  mv.frame()
  assert(mv.window_resized())
  expect_size(640, 480)
  expect_game_size(android and 640 or 160, android and 480 or 120)
  calls = calls + 1
end)
local ResizeObserver = mv.process(function()
  assert(mv.window_resized())
  resize_observer_calls = resize_observer_calls + 1
end)
mv.start(function()
  assert(debug == standard_debug)
  local initial = mv.debug_config()
  assert(initial.fps and initial.stats and initial.colliders and initial.world)
  mv.set_debug {fps = true, stats = true, colliders = false, world = false}
  initial = mv.debug_config()
  assert(initial.fps and initial.stats and not initial.colliders and not initial.world)
  initial.fps = false
  assert(mv.debug_config().fps)
  mv.set_debug {stats = false, colliders = true}
  assert(mv.debug.config().colliders and not mv.debug.config().stats)
  mv.set_debug {}
  assert(mv.debug.config().colliders and not mv.debug.config().stats)
  assert(not pcall(mv.set_debug, {world = "yes"}))
  assert(mv.debug_config().colliders and not mv.debug_config().world)
  assert(not pcall(mv.set_debug, {fps = false, unknown = true}))
  assert(mv.debug_config().fps and not mv.debug_config().world)
  mv.set_debug(true)
  assert(mv.debug_config().fps and mv.debug_config().stats and
    mv.debug_config().colliders and mv.debug_config().world)
  mv.set_debug(false)
  for _, enabled in pairs(mv.debug_config()) do assert(not enabled) end
  mv.set_debug {colliders = true}
  mv.import_globals()
  assert(set_mode == nil and mode == nil and size == nil and set_size == nil)
  assert(game_size == mv.game_size and window_to_game == mv.window_to_game and
    mouse_game_position == mv.mouse_game_position)
  assert(window_resized == mv.window_resized and window_position == mv.window_position and
    set_window_position == mv.set_window_position and window_state == mv.window_state)
  assert(set_title == mv.set_title and set_title == mv.window.set_title)
  assert(debug_config().colliders)
  set_debug {colliders = false}
  assert(not debug_config().colliders)
  expect_size(320, 240)
  expect_game_size(android and 320 or 160, android and 240 or 120)
  resize_error("width")
  resize_error("height", 320)
  resize_error("width", nil, 240)
  resize_error("height", 320, nil)
  for _, invalid in ipairs {true, false, "320", 1.5, 1.0, math.huge, 0/0, -1, 0, 2147483648} do
    resize_error("width", invalid, 240)
    resize_error("height", 320, invalid)
    expect_size(320, 240)
  end
  mv.set_window_size(1, 2147483647)
  expect_size(1, 2147483647)
  mv.set_window_size(360, 270)
  mv.set_window_size(360, 270)
  expect_size(360, 270)
  ResizeObserver()
  Resize()
end, options)
assert(calls == 1)
assert(resize_observer_calls == 1)
resize_error("requires a running game", 320, 240)
expect_size(640, 480)
assert(not pcall(mv.start, init))
