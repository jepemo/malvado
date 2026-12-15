-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
assert(process == nil and frame == nil and start == nil)
assert(rand_seed == nil and type(mv.rand_seed) == "function")
assert(mv.get_screen_width == nil and mv.get_screen_height == nil)
mv.unlisted_extension = function() end
KEY_UP = "occupied"
local constants_ok = pcall(mv.import_globals)
assert(not constants_ok and process == nil and KEY_UP == "occupied")
KEY_UP = nil
key = "occupied"
local ok, message = pcall(mv.import_globals)
assert(not ok and message:find("global already exists: key", 1, true))
assert(process == nil and frame == nil and start == nil and key == "occupied")
key = nil
local meta_calls = 0
local previous_meta = getmetatable(_G)
setmetatable(_G, {
  __index = function() meta_calls = meta_calls + 1 end,
  __newindex = function() error("global import invoked __newindex") end
})
mv.import_globals()
mv.import_globals()
setmetatable(_G, previous_meta)
assert(meta_calls == 0)
for name, value in pairs(mv) do
  if name ~= "import_globals" and name ~= "legacy_fpg" and name ~= "unlisted_extension" and
      (type(value) == "function" or name == "process" or name == "collision" or name:match("^[A-Z][A-Z0-9_]*$")) then
    assert(rawget(_G, name) == value, "missing global export: " .. name)
  end
end
assert(process == mv.process and frame == mv.frame and start == mv.start)
assert(window_size == mv.window_size)
assert(game_size == mv.game.size and window_to_game == mv.window.to_game)
assert(get_screen_width == nil and get_screen_height == nil)
assert(not pcall(window_size))
assert(process.frame == frame and process.kill == mv.kill)
assert(process.SIGNAL_KILL == SIGNAL_KILL)
assert(type(process.define(function() end)) == "function")
assert(key == mv.key and draw_text == mv.draw_text and text_size == mv.text_size)
assert(mv.input.key == mv.key and key_down == nil and mv.key_down == nil and mv.input.key_down == nil)
assert(mv.input.KEY_UP == KEY_UP and mv.input.KEY_A == KEY_A)
assert(mv.input.mouse_button == mv.mouse_button)
assert(KEY_UP == mv.KEY_UP and KEY_UP == "up")
assert(KEY_A == "a" and KEY_0 == "0" and SIGNAL_KILL == "kill")
assert(mv.key(KEY_UP) == mv.key("up"))
assert(legacy_fpg == nil and import_globals == nil and unlisted_extension == nil)
assert(collision == mv.collision and type(collision) == "table")
assert(graphics == nil and type(mv.graphics) == "table")

for _, namespace in ipairs({mv.process, mv.input}) do
  for name, value in pairs(namespace) do
    if name ~= "define" and name ~= "collision" and name ~= "collisions" then
      local flat = namespace == mv.process and (name == "query" or name == "raycast")
        and "process_" .. name or name
      assert(rawget(_G, flat) == value, "namespace alias mismatch: " .. name)
    end
  end
end
local registry = debug.getregistry()
local original_globals = registry[2]
for name, value in pairs(mv) do
  if name ~= "import_globals" and name ~= "legacy_fpg" and name ~= "unlisted_extension" and
      (type(value) == "function" or name == "process" or name == "collision" or name:match("^[A-Z][A-Z0-9_]*$")) then
    local scratch = {[name] = "conflict"}
    registry[2] = scratch
    local imported = pcall(mv.import_globals)
    registry[2] = original_globals
    assert(not imported and scratch[name] == "conflict", "missed conflict: " .. name)
    local count = 0
    for _ in pairs(scratch) do count = count + 1 end
    assert(count == 1, "partial import: " .. name)
  end
end

local completed = false
local task = process(function()
  frame()
  completed = true
end)
start(function()
  local width, height = window_size()
  assert(width == 321 and height == 234)
  assert(math.type(width) == "integer" and math.type(height) == "integer")
  task()
end, {width = 321, height = 234})
assert(completed)
