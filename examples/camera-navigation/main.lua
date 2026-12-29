-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
mv.import_globals()

local marker = {x = 80, y = 60}
local Grid = process(function()
  while not key(KEY_ESCAPE) do
    set_color {45, 55, 70, 255}
    for x = -200, 400, 20 do
      draw_line {x1 = x, y1 = -200, x2 = x, y2 = 300, thickness = 1}
    end
    for y = -200, 300, 20 do
      draw_line {x1 = -200, y1 = y, x2 = 400, y2 = y, thickness = 1}
    end
    frame()
  end
end)
local Sprite = process(function() while not key(KEY_ESCAPE) do frame() end end)
local Marker = process(function(self)
  while not key(KEY_ESCAPE) do
    self.x, self.y = marker.x, marker.y
    frame()
  end
end)
local Hud = process(function()
  while not key(KEY_ESCAPE) do
    draw_text {x = 8, y = 8, size = 10,
      text = "Arrows: pan  Z/X: zoom  Click: select"}
    draw_text {x = 8, y = 22, size = 10,
      text = string.format("Marker: %.0f, %.0f  Zoom: %.2g", marker.x, marker.y, camera_zoom())}
    frame()
  end
end)
local Controller = process(function()
  while not key(KEY_ESCAPE) do
    local dx = (key(KEY_RIGHT) and 2 or 0) - (key(KEY_LEFT) and 2 or 0)
    local dy = (key(KEY_DOWN) and 2 or 0) - (key(KEY_UP) and 2 or 0)
    if dx ~= 0 or dy ~= 0 then camera_move(dx, dy) end
    if key_pressed("z") then camera_set_zoom(math.max(1 / 16, camera_zoom() / 2)) end
    if key_pressed("x") then camera_set_zoom(math.min(16, camera_zoom() * 2)) end
    if mouse_pressed(MOUSE_LEFT) then
      local x, y = mouse_game_position()
      if x ~= nil then
        local world_x, world_y = camera_to_world(x, y)
        marker.x = math.floor(world_x / 10 + 0.5) * 10
        marker.y = math.floor(world_y / 10 + 0.5) * 10
      end
    end
    frame()
  end
end)

return {width = 320, height = 200, init = function()
  clear_screen {12, 16, 24, 255}
  Grid()
  Sprite {x = 80, y = 60, graph = rect {width = 16, height = 16, color = CYAN}}
  Marker {x = marker.x, y = marker.y, graph = rect {width = 8, height = 8, color = YELLOW}}
  Hud {camera = false}
  Controller()
end}
