-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
mv.import_globals()

local Target = process(function(self)
  camera_follow(self)
  for _ = 1, 8 do frame() end
  self.x = self.x + 40
  for _ = 1, 8 do frame() end
  fade_to {color = {12, 34, 56, 255}, duration_ms = 0}
  set_debug {stats = true}
  while true do frame() end
end)

local Scene = process(function(self)
  self.region = region {x = 36, y = 60, width = 54, height = 30}
  self.scroll = scroll(10, 5)
  while true do
    draw_rect {x = 140, y = 150, width = 80, height = 60, color = RED}
    frame()
  end
end)

return {
  width = 160, height = 120,
  game_width = 400, game_height = 320, scale_mode = SCALE_FIT,
  init = function()
    clear_screen {0, 0, 0, 255}
    Target({x = 300, y = 250, graph = rect {width = 28, height = 28, color = {0, 255, 0}}})
    Scene()
  end,
}
