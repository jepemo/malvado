-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local file = assert(io.open("docs/api/lua-namespaces.md", "rb"))
local documentation = file:read("a")
file:close()

local namespaces = {"process", "input", "graphics", "collision", "world", "debug", "math", "fpg", "window", "game", "color", "palette", "time", "timer", "storage", "json", "image", "draw", "camera"}
local known, documented = {colors = true}, {}
for _, namespace in ipairs(namespaces) do known[namespace] = true end
local asset_option = assert(os.getenv("MALVADO_INVENTORY_ASSETS"))
local has_assets = asset_option == "1"
assert(has_assets or asset_option == "0")
assert((mv.fpg ~= nil) == has_assets, "FPG namespace does not match the asset build")
assert((mv.graphics.graph ~= nil) == has_assets, "graph selector does not match the asset build")
assert(mv.graphics.sprite == nil, "obsolete sprite selector is exported")
assert(mv.game.size == mv.game_size, "mv.game.size must be the flat game_size function")
assert(mv.window.to_game == mv.window_to_game, "mv.window.to_game must be the flat window_to_game function")
assert(mv.input.mouse_game_position == mv.mouse_game_position,
  "mv.input.mouse_game_position must remain the flat function")
assert(mv.game.args == mv.game_args, "mv.game.args must remain the flat function")
assert(mv.game.info == mv.game_info, "mv.game.info must remain the game_info function")
assert(type(mv.JSON_NULL) == "userdata" and mv.json.NULL == mv.JSON_NULL)
for name, value in pairs(mv.draw) do
  local flat = name == "set_color" and "set_color" or "draw_" .. name
  assert(value == mv[flat], "mv.draw." .. name .. " must be the flat " .. flat .. " function")
end
for name in pairs(mv) do
  local shape = name:match("^draw_(.+)")
  assert(not shape or mv.draw[shape], "missing mv.draw function: " .. name)
end
for name, value in pairs(mv) do
  if type(value) == "table" then
    assert(known[name], "undocumented module namespace: " .. name)
  end
end
for namespace, name in documentation:gmatch("| `mv%.([%w_]+)%.([%w_]+)` |") do
  assert(known[namespace], "unknown namespace in inventory: " .. namespace)
  local key = namespace .. "." .. name
  assert(not documented[key], "duplicate inventory entry: " .. key)
  documented[key] = true
  local optional = namespace == "fpg" or key == "draw.sprite" or (namespace == "graphics" and
    (name == "graph" or name == "animation" or name == "animation_elapsed" or name == "animation_finished"))
  if not optional or has_assets then
    assert(type(mv[namespace]) == "table" and type(mv[namespace][name]) == "function",
      "documented function is missing: " .. key)
  end
end
for _, namespace in ipairs(namespaces) do
  if namespace ~= "fpg" or mv.fpg then
    assert(type(mv[namespace]) == "table", "missing namespace: " .. namespace)
    for name, value in pairs(mv[namespace]) do
      if type(value) == "function" then
        assert(documented[namespace .. "." .. name], "undocumented function: " .. namespace .. "." .. name)
      end
    end
  end
end
