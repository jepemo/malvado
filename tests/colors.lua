-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local palette = {
  BLACK = {0, 0, 0, 255},
  WHITE = {255, 255, 255, 255},
  TRANSPARENT = {0, 0, 0, 0},
  GRAY = {128, 128, 128, 255},
  LIGHT_GRAY = {211, 211, 211, 255},
  DARK_GRAY = {64, 64, 64, 255},
  RED = {255, 0, 0, 255},
  GREEN = {0, 255, 0, 255},
  BLUE = {0, 0, 255, 255},
  YELLOW = {255, 255, 0, 255},
  CYAN = {0, 255, 255, 255},
  MAGENTA = {255, 0, 255, 255},
  ORANGE = {255, 165, 0, 255},
  PURPLE = {128, 0, 128, 255},
  PINK = {255, 192, 203, 255},
  BROWN = {165, 42, 42, 255}
}
local keys = {"r", "g", "b", "a"}

for name, expected in pairs(palette) do
  assert(rawget(_G, name) == nil and mv[name] == nil)
  local color = assert(mv.colors[name])
  assert(type(color) == "userdata")
  for i, key in ipairs(keys) do
    assert(color[i] == expected[i] and color[key] == expected[i], name .. "." .. key)
  end
  assert(not pcall(function() color[4] = -1 end))
  assert(not pcall(function() color.a = -1 end))
  assert(not pcall(rawset, color, 4, -1))
  assert(not pcall(setmetatable, color, {}))
  assert(color[4] == expected[4] and color.a == expected[4])
end
for name in pairs(mv.colors) do assert(palette[name], name) end
assert(mv.colors.RED[0] == nil and mv.colors.RED["r\0"] == nil)

RED = {255, 0, 0, 255}
local ok, message = pcall(mv.import_globals)
assert(not ok and message:find("global already exists: RED", 1, true))
assert(set_color == nil and BLACK == nil)
RED = nil
mv.import_globals()
mv.import_globals()
assert(rgb == mv.rgb and color_from_hex == mv.color_from_hex)
assert(palette_create == mv.palette_create and palette_rotate == mv.palette_rotate)
for name in pairs(palette) do assert(rawget(_G, name) == mv.colors[name]) end
assert(colors == nil and COLOR_RED == nil)
RED = "rebound"
assert(mv.colors.RED.r == 255)
RED = mv.colors.RED

local function assert_rgba(color, expected)
  for i = 1, 4 do assert(color[i] == expected[i], "channel " .. i) end
end

local function check_fade(color, expected)
  mv.fade_to {color = color, duration_ms = 0}
  assert_rgba(mv.fade_color(), expected)
end

local prestart_colors = {mv.rgba(0, 0, 0, 0), mv.rgba(2, 0, 0, 10),
  mv.rgba(20, 0, 0, 20), mv.rgba(30, 0, 0, 30)}
local prestart_palette = mv.palette_create(prestart_colors)
prestart_colors[1][1] = 255
local entry = prestart_palette:get(0)
entry[4] = 255
local snapshot = prestart_palette:colors()
snapshot[1][2] = 255
assert_rgba(prestart_palette:get(0), {0, 0, 0, 0})
assert(prestart_palette:find(mv.rgb(1, 0, 0)) == 0)
local unchanged = prestart_palette:colors()
assert(not pcall(mv.palette_rotate, prestart_palette, {first = 0, last = 4, steps = 1}))
assert(prestart_palette:colors()[1][1] == unchanged[1][1])
prestart_palette:rotate {first = 1, last = 3, steps = math.mininteger}
assert_rgba(prestart_palette:get(0), {0, 0, 0, 0})
assert_rgba(prestart_palette:get(1), {30, 0, 0, 30})
assert_rgba(prestart_palette:get(2), {2, 0, 0, 10})
assert_rgba(prestart_palette:get(3), {20, 0, 0, 20})
local prestart_clone = prestart_palette:clone()
prestart_palette:set(1, mv.colors.WHITE)
assert(prestart_clone:get(1)[1] == 30)
prestart_clone = nil
collectgarbage("collect")
assert(prestart_palette:size() == 4)

local full_palette_colors = {}
for i = 0, 255 do full_palette_colors[i + 1] = mv.rgba(i, 0, 255 - i, i) end
local full_palette = mv.palette_create(full_palette_colors)
assert(full_palette:size() == 256)
assert_rgba(full_palette:get(255), {255, 0, 0, 255})
assert(not pcall(full_palette.get, full_palette, 256))
full_palette_colors[257] = mv.colors.WHITE
assert(not pcall(mv.palette_create, full_palette_colors))

local task = mv.process(function()
  local font = mv.font {size = 20}
  local id = mv.write {font = font, text = "X", x = 0, y = 0, color = WHITE}
  local function apply_color(color)
    mv.set_color(color)
    mv.clear_screen(color)
    mv.draw_text {text = "X", x = 10, y = 10, color = color}
    mv.change_text(id, {color = color})
    mv.delete_text(mv.write {font = font, text = "X", x = 0, y = 0, color = color})
    assert(mv.rect {width = 2, height = 2, color = color})
    assert(mv.graphics.circle {radius = 2, color = color})
  end
  for _, color in ipairs({
    {255, 0, 0}, {255, 0, 0, 255}, {r = 255, g = 0, b = 0},
    {r = 255, g = 0, b = 0, a = 255}, RED
  }) do
    apply_color(color)
    check_fade(color, palette.RED)
  end
  local positional = {1, 2, 3}
  positional[4] = 80
  local named = {r = 1, g = 2, b = 3}
  named.a = 80
  for _, color in ipairs({positional, named}) do
    apply_color(color)
    check_fade(color, {1, 2, 3, 80})
  end
  for name, expected in pairs(palette) do check_fade(mv.colors[name], expected) end

  check_fade(TRANSPARENT, palette.TRANSPARENT)
  for _, invalid in ipairs({
    false, "red", 0, {}, {255, 0}, {1, 2, nil, 4}, {r = 255, g = 0},
    {1, 2, 3, 4, 5}, {1, 2, 3, extra = 4}, {1, 2, 3, [0] = 4},
    {r = 1, g = 2, b = 3, ["a\0"] = 4}, {r = 1, g = 2, b = 3, [4] = 4},
    {1, 2, 3, a = 4}, {1, 2, 3, [true] = 4}, {r = 1, g = 2, b = 3, alpha = 4},
    {1, 2, 256}, {1, -1, 3}, {1, 2, "3"}, {1, 2, 3.0}, {r = 1, g = 2, b = 2.5},
    {1, 2, 3, false}, {1, 2, 3, math.huge}, {1, 2, 3, 0 / 0},
    setmetatable({1, 2}, {__index = function() return 3 end})
  }) do
    assert(not pcall(mv.set_color, invalid))
    assert(not pcall(mv.clear_screen, invalid))
    assert(not pcall(mv.draw_text, {text = "X", x = 0, y = 0, color = invalid}))
    assert(not pcall(mv.write, {font = font, text = "X", x = 0, y = 0, color = invalid}))
    assert(not pcall(mv.change_text, id, {color = invalid}))
    assert(not pcall(mv.rect, 2, 2, {color = invalid}))
    assert(not pcall(mv.graphics.circle, 2, {color = invalid}))
    assert(not pcall(mv.fade_to, {color = invalid, duration_ms = 0}))
  end
  assert_rgba(mv.fade_color(), palette.TRANSPARENT)

  local red = mv.rgb(255, 0, 0)
  assert(red[1] == 255 and red[4] == 255)
  assert(mv.color.rgba(1, 2, 3, 4)[4] == 4)
  local hex_red = mv.color_from_hex("#FF0000")
  assert(hex_red[1] == 255 and hex_red[2] == 0 and hex_red[3] == 0)
  assert(mv.color_to_hex(hex_red) == "#FF0000")
  local hue, saturation, value = mv.color_to_hsv(hex_red)
  assert(hue == 0 and saturation == 1 and value == 1)
  assert(mv.color.hsv(0, 1, 1)[1] == 255)
  assert(mv.color.lerp(mv.colors.BLACK, mv.colors.WHITE, 0.5)[1] == 128)
  assert(mv.color.lighten(mv.colors.BLACK, 1)[1] == 255)
  assert(mv.color.darken(mv.colors.WHITE, 1)[1] == 0)
  assert(mv.color.grayscale(red)[1] == 54)
  assert(mv.color.with_alpha(red, 12)[4] == 12)
  assert(not pcall(function() return mv.colors.RED:to_hex() end))
  assert(not pcall(mv.rgb, 1.0, 2, 3) and not pcall(mv.hsv, "0", 1, 1))
  assert(not pcall(mv.color_from_hex, "#fff") and not pcall(mv.rgb, 1, 2, nil))

  local colors = {mv.colors.RED, mv.colors.GREEN, mv.colors.BLUE}
  local palette = mv.palette_create(colors)
  assert(palette:size() == 3 and mv.palette_get(palette, 0)[1] == 255)
  assert(palette:find(mv.colors.GREEN) == 1)
  local clone = palette:clone()
  palette:set(1, mv.colors.WHITE)
  assert(clone:get(1)[2] == 255 and palette:get(1)[1] == 255)
  palette:rotate {first = 0, last = 2}
  assert(palette:get(0)[1] == 0 and #palette:colors() == 3)
  assert(not pcall(mv.palette_create, {[1] = mv.colors.RED, [3] = mv.colors.BLUE}))
  assert(not pcall(mv.palette_create, setmetatable({mv.colors.RED}, {})))
  assert(not pcall(palette.rotate, palette, 0, 3))
  assert(not pcall(mv.palette_rotate, palette, {first = 0, last = 2, extra = 1}))
  assert(not pcall(mv.palette_rotate, palette, {first = 0, last = 2, steps = 1.5}))
  local tie = mv.palette_create({mv.rgb(0, 0, 0), mv.rgb(2, 0, 0)})
  assert(tie:find(mv.rgb(1, 0, 0)) == 0)
  tie = nil
  collectgarbage("collect")
  local palette_process = mv.process.define(function(self) assert(self.colors == palette) end,
    {defaults = {colors = palette}})
  local defaults_one = palette_process()
  local defaults_two = palette_process()
  local defaults_clone = mv.palette_clone(prestart_palette)
  assert(defaults_one ~= defaults_two and defaults_one.colors == palette and
    defaults_two.colors == palette and defaults_clone:get(0)[1] == prestart_palette:get(0)[1])
  palette:set(0, mv.colors.WHITE)
  assert(defaults_one.colors:get(0)[1] == 255 and defaults_two.colors:get(0)[1] == 255)
  defaults_clone = nil
  assert(prestart_palette:size() == 4)
end)
mv.start(function() task() end)
