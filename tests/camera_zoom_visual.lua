-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local legacy = require("malvado.compat.legacy")
mv.import_globals()
-- Capture the legacy immediate-image frame without replacing the modern API.
local modern_frame, modern_fade_off, modern_fade_on = frame, fade_off, fade_on
frame, fade_off, fade_on = nil, nil, nil
legacy.import_globals()
local legacy_frame = frame
frame, fade_off, fade_on = modern_frame, modern_fade_off, modern_fade_on

local Actor = process(function() while true do frame() end end)
local Legacy = process(function()
  while true do legacy_frame() end
end)
local Drawer = process(function()
  while true do
    set_color(YELLOW)
    draw_line {x1 = 20, y1 = 50, x2 = 30, y2 = 50, thickness = 2}
    set_color(MAGENTA)
    draw_text {x = 70, y = 40, text = "Z", size = 10}
    frame()
  end
end)
local Controller = process(function()
  for _ = 1, 9 do frame() end
  camera_set_zoom(0.5)
  for _ = 1, 10 do frame() end
  camera_set_zoom(1)
  while true do frame() end
end)

return {width = 200, height = 120, init = function()
  clear_screen(BLACK)
  set_debug {bounds = true, pivots = true}
  camera_set_zoom(2)
  Actor {x = 20, y = 20, graph = rect {width = 10, height = 10, color = RED}}
  Actor {x = 60, y = 20, scroll = scroll(5, 0), graph = circle {radius = 5, color = BLUE}}
  local sprite = image_create(8, 8, WHITE)
  for y = 4, 7 do
    for x = 4, 7 do image_set_pixel(sprite, x, y, TRANSPARENT) end
  end
  Actor {x = 80, y = 50, graph = sprite, alpha = 0.5, blend = "add"}
  local source_palette = palette_create {RED, GREEN, BLUE}
  local indexed = load_indexed_image("fixtures/red.png", source_palette)
  Actor {x = 85, y = 15, graph = indexed,
    palette = palette_create {MAGENTA, GREEN, BLUE}}
  Legacy {x = 40, y = 40, graph = load_image("fixtures/red.png")}
  local large_origin = 1073741824
  local large_camera = camera_create {x = large_origin, y = large_origin, zoom = 2}
  Legacy {x = large_origin + 60, y = large_origin + 45, camera = large_camera,
    graph = load_image("fixtures/red.png")}
  local view = camera_create {x = 100, y = 100, zoom = 0.5,
    viewport = region {x = 100, y = 80, width = 60, height = 30}}
  Actor {x = 110, y = 110, camera = view, graph = rect {width = 10, height = 10, color = GREEN}}
  Actor {x = 150, y = 20, camera = false, graph = rect {width = 10, height = 10, color = GREEN}}
  Drawer()
  Controller()
end}
