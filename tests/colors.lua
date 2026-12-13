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
  assert(mv.colors.RED:to_hex() == "#FF0000")
  assert(mv.colors.RED:with_alpha(12)[4] == 12)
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
  local full_palette = {}
  for i = 1, 256 do full_palette[i] = mv.rgb(i - 1, 0, 0) end
  local full = mv.palette_create(full_palette)
  assert(full:size() == 256 and full:get(255)[1] == 255)
  full_palette[257] = mv.rgb(0, 0, 0)
  assert(not pcall(mv.palette_create, full_palette))
  assert(pcall(mv.palette_create, {
    mv.rgb(0, 0, 0), mv.rgb(1, 0, 0), mv.rgb(2, 0, 0), mv.rgb(3, 0, 0),
    mv.rgb(4, 0, 0), mv.rgb(5, 0, 0), mv.rgb(6, 0, 0), mv.rgb(7, 0, 0),
    mv.rgb(8, 0, 0), mv.rgb(9, 0, 0), mv.rgb(10, 0, 0), mv.rgb(11, 0, 0),
    mv.rgb(12, 0, 0), mv.rgb(13, 0, 0), mv.rgb(14, 0, 0), mv.rgb(15, 0, 0),
    mv.rgb(16, 0, 0), mv.rgb(17, 0, 0), mv.rgb(18, 0, 0), mv.rgb(19, 0, 0),
    mv.rgb(20, 0, 0), mv.rgb(21, 0, 0), mv.rgb(22, 0, 0), mv.rgb(23, 0, 0),
    mv.rgb(24, 0, 0), mv.rgb(25, 0, 0), mv.rgb(26, 0, 0), mv.rgb(27, 0, 0),
    mv.rgb(28, 0, 0), mv.rgb(29, 0, 0), mv.rgb(30, 0, 0), mv.rgb(31, 0, 0),
    mv.rgb(32, 0, 0), mv.rgb(33, 0, 0), mv.rgb(34, 0, 0), mv.rgb(35, 0, 0),
    mv.rgb(36, 0, 0), mv.rgb(37, 0, 0), mv.rgb(38, 0, 0), mv.rgb(39, 0, 0),
    mv.rgb(40, 0, 0), mv.rgb(41, 0, 0), mv.rgb(42, 0, 0), mv.rgb(43, 0, 0),
    mv.rgb(44, 0, 0), mv.rgb(45, 0, 0), mv.rgb(46, 0, 0), mv.rgb(47, 0, 0),
    mv.rgb(48, 0, 0), mv.rgb(49, 0, 0), mv.rgb(50, 0, 0), mv.rgb(51, 0, 0),
    mv.rgb(52, 0, 0), mv.rgb(53, 0, 0), mv.rgb(54, 0, 0), mv.rgb(55, 0, 0),
    mv.rgb(56, 0, 0), mv.rgb(57, 0, 0), mv.rgb(58, 0, 0), mv.rgb(59, 0, 0),
    mv.rgb(60, 0, 0), mv.rgb(61, 0, 0), mv.rgb(62, 0, 0), mv.rgb(63, 0, 0),
    mv.rgb(64, 0, 0), mv.rgb(65, 0, 0), mv.rgb(66, 0, 0), mv.rgb(67, 0, 0),
    mv.rgb(68, 0, 0), mv.rgb(69, 0, 0), mv.rgb(70, 0, 0), mv.rgb(71, 0, 0),
    mv.rgb(72, 0, 0), mv.rgb(73, 0, 0), mv.rgb(74, 0, 0), mv.rgb(75, 0, 0),
    mv.rgb(76, 0, 0), mv.rgb(77, 0, 0), mv.rgb(78, 0, 0), mv.rgb(79, 0, 0),
    mv.rgb(80, 0, 0), mv.rgb(81, 0, 0), mv.rgb(82, 0, 0), mv.rgb(83, 0, 0),
    mv.rgb(84, 0, 0), mv.rgb(85, 0, 0), mv.rgb(86, 0, 0), mv.rgb(87, 0, 0),
    mv.rgb(88, 0, 0), mv.rgb(89, 0, 0), mv.rgb(90, 0, 0), mv.rgb(91, 0, 0),
    mv.rgb(92, 0, 0), mv.rgb(93, 0, 0), mv.rgb(94, 0, 0), mv.rgb(95, 0, 0),
    mv.rgb(96, 0, 0), mv.rgb(97, 0, 0), mv.rgb(98, 0, 0), mv.rgb(99, 0, 0),
    mv.rgb(100, 0, 0), mv.rgb(101, 0, 0), mv.rgb(102, 0, 0), mv.rgb(103, 0, 0),
    mv.rgb(104, 0, 0), mv.rgb(105, 0, 0), mv.rgb(106, 0, 0), mv.rgb(107, 0, 0),
    mv.rgb(108, 0, 0), mv.rgb(109, 0, 0), mv.rgb(110, 0, 0), mv.rgb(111, 0, 0),
    mv.rgb(112, 0, 0), mv.rgb(113, 0, 0), mv.rgb(114, 0, 0), mv.rgb(115, 0, 0),
    mv.rgb(116, 0, 0), mv.rgb(117, 0, 0), mv.rgb(118, 0, 0), mv.rgb(119, 0, 0),
    mv.rgb(120, 0, 0), mv.rgb(121, 0, 0), mv.rgb(122, 0, 0), mv.rgb(123, 0, 0),
    mv.rgb(124, 0, 0), mv.rgb(125, 0, 0), mv.rgb(126, 0, 0), mv.rgb(127, 0, 0),
    mv.rgb(128, 0, 0), mv.rgb(129, 0, 0), mv.rgb(130, 0, 0), mv.rgb(131, 0, 0),
    mv.rgb(132, 0, 0), mv.rgb(133, 0, 0), mv.rgb(134, 0, 0), mv.rgb(135, 0, 0),
    mv.rgb(136, 0, 0), mv.rgb(137, 0, 0), mv.rgb(138, 0, 0), mv.rgb(139, 0, 0),
    mv.rgb(140, 0, 0), mv.rgb(141, 0, 0), mv.rgb(142, 0, 0), mv.rgb(143, 0, 0),
    mv.rgb(144, 0, 0), mv.rgb(145, 0, 0), mv.rgb(146, 0, 0), mv.rgb(147, 0, 0),
    mv.rgb(148, 0, 0), mv.rgb(149, 0, 0), mv.rgb(150, 0, 0), mv.rgb(151, 0, 0),
    mv.rgb(152, 0, 0), mv.rgb(153, 0, 0), mv.rgb(154, 0, 0), mv.rgb(155, 0, 0),
    mv.rgb(156, 0, 0), mv.rgb(157, 0, 0), mv.rgb(158, 0, 0), mv.rgb(159, 0, 0),
    mv.rgb(160, 0, 0), mv.rgb(161, 0, 0), mv.rgb(162, 0, 0), mv.rgb(163, 0, 0),
    mv.rgb(164, 0, 0), mv.rgb(165, 0, 0), mv.rgb(166, 0, 0), mv.rgb(167, 0, 0),
    mv.rgb(168, 0, 0), mv.rgb(169, 0, 0), mv.rgb(170, 0, 0), mv.rgb(171, 0, 0),
    mv.rgb(172, 0, 0), mv.rgb(173, 0, 0), mv.rgb(174, 0, 0), mv.rgb(175, 0, 0),
    mv.rgb(176, 0, 0), mv.rgb(177, 0, 0), mv.rgb(178, 0, 0), mv.rgb(179, 0, 0),
    mv.rgb(180, 0, 0), mv.rgb(181, 0, 0), mv.rgb(182, 0, 0), mv.rgb(183, 0, 0),
    mv.rgb(184, 0, 0), mv.rgb(185, 0, 0), mv.rgb(186, 0, 0), mv.rgb(187, 0, 0),
    mv.rgb(188, 0, 0), mv.rgb(189, 0, 0), mv.rgb(190, 0, 0), mv.rgb(191, 0, 0),
    mv.rgb(192, 0, 0), mv.rgb(193, 0, 0), mv.rgb(194, 0, 0), mv.rgb(195, 0, 0),
    mv.rgb(196, 0, 0), mv.rgb(197, 0, 0), mv.rgb(198, 0, 0), mv.rgb(199, 0, 0),
    mv.rgb(200, 0, 0), mv.rgb(201, 0, 0), mv.rgb(202, 0, 0), mv.rgb(203, 0, 0),
    mv.rgb(204, 0, 0), mv.rgb(205, 0, 0), mv.rgb(206, 0, 0), mv.rgb(207, 0, 0),
    mv.rgb(208, 0, 0), mv.rgb(209, 0, 0), mv.rgb(210, 0, 0), mv.rgb(211, 0, 0),
    mv.rgb(212, 0, 0), mv.rgb(213, 0, 0), mv.rgb(214, 0, 0), mv.rgb(215, 0, 0),
    mv.rgb(216, 0, 0), mv.rgb(217, 0, 0), mv.rgb(218, 0, 0), mv.rgb(219, 0, 0),
    mv.rgb(220, 0, 0), mv.rgb(221, 0, 0), mv.rgb(222, 0, 0), mv.rgb(223, 0, 0),
    mv.rgb(224, 0, 0), mv.rgb(225, 0, 0), mv.rgb(226, 0, 0), mv.rgb(227, 0, 0),
    mv.rgb(228, 0, 0), mv.rgb(229, 0, 0), mv.rgb(230, 0, 0), mv.rgb(231, 0, 0),
    mv.rgb(232, 0, 0), mv.rgb(233, 0, 0), mv.rgb(234, 0, 0), mv.rgb(235, 0, 0),
    mv.rgb(236, 0, 0), mv.rgb(237, 0, 0), mv.rgb(238, 0, 0), mv.rgb(239, 0, 0),
    mv.rgb(240, 0, 0), mv.rgb(241, 0, 0), mv.rgb(242, 0, 0), mv.rgb(243, 0, 0),
    mv.rgb(244, 0, 0), mv.rgb(245, 0, 0), mv.rgb(246, 0, 0), mv.rgb(247, 0, 0),
    mv.rgb(248, 0, 0), mv.rgb(249, 0, 0), mv.rgb(250, 0, 0), mv.rgb(251, 0, 0),
    mv.rgb(252, 0, 0), mv.rgb(253, 0, 0), mv.rgb(254, 0, 0), mv.rgb(255, 0, 0)
  }))
  local palette_process = mv.process.define(function(self) assert(self.colors == palette) end,
    {defaults = {colors = palette}})
  local defaults_one = palette_process()
  local defaults_two = palette_process()
  local defaults_clone = mv.palette_clone(palette)
  assert(defaults_one ~= defaults_two and defaults_one.colors == palette and
    defaults_two.colors == palette and defaults_clone:get(0)[1] == palette:get(0)[1])
  palette:set(0, mv.colors.WHITE)
  assert(defaults_one.colors:get(0)[1] == 255 and defaults_two.colors:get(0)[1] == 255)
  defaults_clone = nil
end)
mv.start(function() task() end)
