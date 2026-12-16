-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local smoke = mv.game.args()[1] == "--smoke"
local red, green = mv.rgb(220, 35, 40), mv.rgb(35, 200, 80)

local Light = mv.process(function(self)
  mv.wait(self.offset)
  while true do
    mv.draw_circle {x = self.x, y = 100, radius = 25, color = red}
    mv.wait(5000)
    mv.draw_circle {x = self.x, y = 100, radius = 25, color = green}
    mv.wait(1500)
    if smoke then return end
  end
end)

mv.start(function()
  Light {x = 100, offset = 0}
  Light {x = 220, offset = 1500}
end)
