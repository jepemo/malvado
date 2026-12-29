-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
assert(mv.draw_box == nil and mv.draw_fcircle == nil)
assert(not pcall(mv.draw_rect, {x = 0, y = 0, width = 5, height = 5}))
assert(not pcall(mv.set_color, {-1, 0, 0, 255}))
local ok, message = pcall(mv.set_color, {-1, 0, 0, 255})
assert(not ok and message:find("color channel 1 must be an integer in 0..255", 1, true))
assert(not pcall(mv.set_color, {0, 0, 256, 255}))
mv.clear_screen {0, 127, 255, 255}
for channel = 1, 3 do
  for _, value in ipairs({-1, 256, 0x100000000, -0x100000000, math.maxinteger, math.mininteger}) do
    local rgba = {12, 34, 56, 255}
    rgba[channel] = value
    assert(not pcall(mv.clear_screen, rgba))
  end
end
local task = mv.process(function()
  for _, key in ipairs({"x", "y", "size"}) do
    for _, value in ipairs({0x100000000, -0x100000000, math.maxinteger, math.mininteger}) do
      local options = {text = "text", x = 0, y = 0, size = 20}
      options[key] = value
      assert(not pcall(mv.draw_text, options))
    end
  end
  assert(not pcall(mv.draw_text, {text = "A\0B", x = 0, y = 0, size = 20}))
  assert(mv.snapshot().processes[1].draw_commands == 0)
  mv.draw_text {text = "text", x = -2147483648, y = 2147483647, size = 20}
  local min, max = -2147483648, 2147483647
  local function rejects(draw, valid, field, values)
    for _, value in ipairs(values) do
      local options = {}
      for name, original in pairs(valid) do options[name] = original end
      if value == false and valid[field] ~= nil then
        options[field] = nil
      else
        options[field] = value
      end
      assert(not pcall(draw, options), field .. " accepted " .. tostring(value))
    end
  end

  local rect = {x = 0, y = 0, width = 5, height = 5}
  local circle = {x = 5, y = 5, radius = 2}
  local line = {x1 = 0, y1 = 0, x2 = 2, y2 = 3}
  for _, item in ipairs({
    {mv.draw_rect, rect}, {mv.draw_circle, circle}, {mv.draw_line, line}
  }) do
    local draw, options = item[1], item[2]
    for name in pairs(options) do
      rejects(draw, options, name, {false, "2", 1.5, min - 1, max + 1, math.huge, 0/0})
    end
    rejects(draw, options, "color", {{256, 0, 0}, "red"})
    rejects(draw, options, "extra", {1})
    assert(not pcall(draw, options, {}))
  end
  rejects(mv.draw_rect, rect, "filled", {1, "true"})
  rejects(mv.draw_circle, circle, "filled", {0, "false"})
  rejects(mv.draw_rect, rect, "width", {0, -1})
  rejects(mv.draw_rect, rect, "height", {0, -1})
  rejects(mv.draw_rect, rect, "x", {max - 4, max})
  rejects(mv.draw_rect, rect, "y", {max - 4, max})
  rejects(mv.draw_circle, circle, "radius", {0, -1, max})
  for _, axis in ipairs({"x", "y"}) do
    rejects(mv.draw_circle, circle, axis, {min, min + 1, max - 1, max})
  end
  rejects(mv.draw_line, line, "thickness", {false, 0, -1, "2", 0/0, math.huge, 1e-40, 1e38})
  rejects(mv.draw_rect, rect, "radius", {false, -1, "2", 0/0, math.huge})

  local function points(...)
    local list, values = {}, {...}
    for i = 1, #values, 2 do list[#list + 1] = {x = values[i], y = values[i + 1]} end
    return list
  end
  local integers = {false, "2", 1.5, min - 1, max + 1, math.huge, 0/0}
  local point = {x = 0, y = 0}
  local triangle = {x1 = 0, y1 = 0, x2 = 9, y2 = 0, x3 = 0, y3 = 9}
  local ellipse = {x = 9, y = 9, radius_x = 5, radius_y = 3}
  local polygon = {points = points(0, 0, 9, 0, 9, 9)}
  local polyline = {points = points(0, 0, 9, 9, 9, 0, 0, 9)}
  local arc = {x = 9, y = 9, radius = 5, start_angle = 0, sweep_angle = 90}
  local bezier = {points = points(0, 0, 9, 0, 9, 9, 0, 9)}
  for _, item in ipairs({
    {mv.draw_point, point}, {mv.draw_triangle, triangle}, {mv.draw_ellipse, ellipse},
    {mv.draw_polygon, polygon}, {mv.draw_polyline, polyline}, {mv.draw_arc, arc},
    {mv.draw_sector, arc}, {mv.draw_bezier, bezier}
  }) do
    local draw, options = item[1], item[2]
    for name in pairs(options) do
      if name == "points" then
        rejects(draw, options, name, {false, 1, "x", {}, {1, 2, 3}, points(0, 0),
          {{x = 0, y = 0}, {x = 9}, {x = 9, y = 9}}, {{x = 0, y = 0}, {x = 9, y = 0.5}, {x = 9, y = 9}},
          {{x = 0, y = 0}, {x = 9, y = 0, z = 1}, {x = 9, y = 9}}, {{0, 0}, {9, 0}, {9, 9}},
          {{x = 0, y = 0}, {x = 9, y = 0}, {x = 9, y = 9}, n = 3},
          {[1] = {x = 0, y = 0}, [2] = {x = 9, y = 0}, [3] = {x = 9, y = 9}, [9] = {x = 0, y = 9}}})
        local many = {}
        for i = 1, 257 do many[i] = {x = i, y = i * i} end
        rejects(draw, options, name, {many})
      elseif name:find("angle") then
        rejects(draw, options, name, {false, "2", math.huge, 0/0})
      else
        rejects(draw, options, name, integers)
      end
    end
    rejects(draw, options, "color", {{256, 0, 0}, "red"})
    rejects(draw, options, "extra", {1})
    assert(not pcall(draw, options, {}) and not pcall(draw))
    if draw ~= mv.draw_point then
      rejects(draw, options, "thickness", {false, 0, -1, "2", 0/0, math.huge, 1e-40, 1e38})
    end
  end
  for _, item in ipairs({{mv.draw_rect, rect}, {mv.draw_circle, circle}, {mv.draw_triangle, triangle},
    {mv.draw_ellipse, ellipse}, {mv.draw_polygon, polygon}, {mv.draw_sector, arc}}) do
    rejects(item[1], item[2], "filled", {1, "true"})
    -- The thickness is checked also for a filled shape.
    rejects(item[1], item[2], "thickness", {false, 0, -1, "2", 0/0, math.huge, 1e-40, 1e38})
  end
  rejects(mv.draw_point, point, "thickness", {1})
  rejects(mv.draw_polyline, polyline, "closed", {1, "true"})
  rejects(mv.draw_polyline, polyline, "filled", {true})
  rejects(mv.draw_arc, arc, "filled", {true})
  rejects(mv.draw_ellipse, ellipse, "angle", {false, "2", math.huge, 0/0})
  rejects(mv.draw_ellipse, ellipse, "radius_x", {0, -1, max})
  rejects(mv.draw_arc, arc, "sweep_angle", {360.5, -361})
  rejects(mv.draw_sector, arc, "radius", {0, -1, max})
  rejects(mv.draw_triangle, triangle, "y3", {0})
  rejects(mv.draw_bezier, bezier, "points", {points(0, 0, 9, 0), points(0, 0, 9, 0, 9, 9, 0, 9, 5, 5)})
  rejects(mv.draw_polygon, polygon, "points", {
    points(0, 0, 9, 9, 9, 0, 0, 9), points(0, 0, 9, 0, 9, 9, 0, 0), points(0, 0, 5, 0, 9, 0)
  })
  local bow_tie, reason = pcall(mv.draw_polygon, {points = points(0, 0, 9, 9, 9, 0, 0, 9)})
  assert(not bow_tie and reason:find("invalid polygon", 1, true))
  local two = {points = points(0, 0, 9, 9, 0, 0), closed = true}
  assert(not pcall(mv.draw_polyline, two))
  assert(mv.snapshot().processes[1].draw_commands == 1)

  mv.set_color {10, 20, 30, 40}
  mv.draw_rect {x = min, y = max - 1, width = 1, height = 1}
  mv.draw_rect {x = 0, y = 0, width = 5, height = 5, filled = false, color = mv.colors.RED}
  mv.draw_circle {x = min + 2, y = max - 2, radius = 2, color = {1, 2, 3}}
  mv.draw_circle {x = 5, y = 5, radius = 2, filled = false, color = {r = 1, g = 2, b = 3, a = 4}}
  mv.draw_line {x1 = min, y1 = 0, x2 = max, y2 = 0}
  mv.draw_line {x1 = 2.0, y1 = 2, x2 = 2, y2 = 3, thickness = 1.5, color = {1, 2, 3, 4}}
  assert(mv.snapshot().processes[1].draw_commands == 7)
  local count = 7
  local function records(draw, options)
    assert(select("#", draw(options)) == 0)
    count = count + 1
    assert(mv.snapshot().processes[1].draw_commands == count)
  end
  records(mv.draw_point, {x = min, y = max - 1, color = mv.colors.RED})
  records(mv.draw_rect, {x = 0, y = 0, width = 9, height = 9, radius = 0, filled = false, thickness = 2.5})
  records(mv.draw_rect, {x = 0, y = 0, width = 9, height = 9, radius = 99.5})
  records(mv.draw_circle, {x = 5, y = 5, radius = 2, filled = false, thickness = 3})
  for _, filled in ipairs({true, false}) do
    records(mv.draw_triangle, {x1 = 0, y1 = 0, x2 = 9, y2 = 0, x3 = 0, y3 = 9, filled = filled, thickness = 2})
    records(mv.draw_triangle, {x1 = 0, y1 = 0, x2 = 0, y2 = 9, x3 = 9, y3 = 0, filled = filled})
    records(mv.draw_ellipse, {x = 9, y = 9, radius_x = 5, radius_y = 3, angle = -30.5, filled = filled})
    records(mv.draw_polygon, {points = points(0, 0, 40, 0, 40, 40, 20, 10, 0, 40), filled = filled})
    records(mv.draw_sector, {x = 9, y = 9, radius = 5, start_angle = 350, sweep_angle = -120, filled = filled})
  end
  records(mv.draw_polyline, polyline)
  records(mv.draw_polyline, {points = polyline.points, closed = true, thickness = 3, color = {1, 2, 3, 4}})
  records(mv.draw_arc, {x = 9, y = 9, radius = 5, start_angle = 1e9, sweep_angle = 360})
  records(mv.draw_bezier, {points = points(0, 0, 9, 9, 18, 0), thickness = 2})
  records(mv.draw_bezier, bezier)
  records(mv.draw.polygon, polygon)
  -- A zero sweep is valid and draws nothing.
  arc.sweep_angle = 0
  mv.draw_arc(arc)
  mv.draw_sector(arc)
  assert(mv.snapshot().processes[1].draw_commands == count)
  mv.frame()
end)
-- The new names have the usual import rules.
draw_bezier = "used by the game"
local imported, conflict = pcall(mv.import_globals)
assert(not imported and conflict:find("global already exists: draw_bezier", 1, true))
assert(draw_point == nil)
draw_bezier = nil
mv.import_globals()
mv.import_globals()
for _, name in ipairs({"point", "line", "rect", "circle", "triangle", "ellipse", "polygon", "polyline",
  "arc", "sector", "bezier", "text", "image"}) do
  assert(_G["draw_" .. name] == mv.draw[name] and mv.draw[name] == mv["draw_" .. name])
end
assert(set_color == mv.draw.set_color and mv.draw.sprite == mv.draw_sprite and draw == nil)
mv.start(function() task() end)
