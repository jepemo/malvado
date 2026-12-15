-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local smoke = mv.game.args()[1] == "--smoke"
local blue, yellow = mv.rgb(90, 160, 230), mv.rgb(250, 210, 80)

local Player = mv.process(function(self)
  local cooldown = mv.timer.create(0)
  local shot = mv.timer.create(0)
  while true do
    if mv.key(mv.KEY_LEFT) then self.x = self.x - 100 * self.delta end
    if mv.key(mv.KEY_RIGHT) then self.x = self.x + 100 * self.delta end
    if mv.key(mv.KEY_UP) then self.y = self.y - 100 * self.delta end
    if mv.key(mv.KEY_DOWN) then self.y = self.y + 100 * self.delta end
    if (smoke or mv.key(mv.KEY_SPACE)) and cooldown:finished() then
      cooldown:reset(500)
      shot:reset(100)
    end
    local x, y = math.floor(self.x), math.floor(self.y)
    mv.draw_circle {x = x, y = y, radius = 12, color = blue}
    if not shot:finished() then
      mv.draw_line {x1 = x + 12, y1 = y, x2 = x + 95, y2 = y, color = yellow}
    end
    if smoke and mv.time.ticks() == 32 then return end
    mv.frame()
  end
end)

mv.start(function() Player {x = 120, y = 100} end)
