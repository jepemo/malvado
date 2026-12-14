-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")

assert(mv.game.size == mv.game_size)
assert(mv.window.to_game == mv.window_to_game)
assert(mv.input.mouse_game_position == mv.mouse_game_position)
assert(mv.game.args == mv.game_args)
assert(mv.game.info == mv.game_info)

assert(not pcall(mv.game.size), "game size must reject calls before startup")
local x, y = mv.window.to_game(0, 0)
assert(x == nil and y == nil, "window coordinates are unavailable before startup")
assert(not pcall(mv.game.size, "extra"), "game size must reject extra arguments")
assert(not pcall(mv.window.to_game, 0), "window conversion must reject missing arguments")

if os.getenv("MALVADO_TEST_ANDROID") == "1" then
  local ok, message = pcall(mv.start, function() end, {
    width = 640, height = 480, game_width = 320, game_height = 180,
  })
  assert(not ok and message:find("virtual game resolution is not supported on Android", 1, true), message)
  mv.start(function()
    local width, height = mv.game.size()
    assert(width == 640 and height == 480)
    assert(mv.window.size == mv.window_size)
    assert(mv.game.size == mv.game_size)
    assert(mv.window.to_game == mv.window_to_game)
    assert(mv.input.mouse_game_position == mv.mouse_game_position)
    assert(mv.game.args == mv.game_args and mv.game.info == mv.game_info)
  end, {width = 640, height = 480})
  return
end

mv.start(function()
  local width, height = mv.game.size()
  assert(width == 320 and height == 180)
  assert(math.type(width) == "integer" and math.type(height) == "integer")
  local game_x, game_y = mv.window.to_game(0, 0)
  assert(game_x == nil and game_y == nil, "headless conversion must return nil, nil")
  assert(not pcall(mv.game.size, 1), "game size must reject extra arguments after startup")
  assert(not pcall(mv.window.to_game, 0, 0, 1), "window conversion must reject extra arguments")
end, {width = 640, height = 480, game_width = 320, game_height = 180})
