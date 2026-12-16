-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local countdown
local smoke = mv.game.args()[1] == "--smoke"

local StartCountdown = mv.process(function()
  countdown = mv.timer.create(5000)
end)

local Controls = mv.process(function()
  local previous
  while true do
    local tick = mv.time.ticks()
    if mv.key_pressed(mv.KEY_R) or (smoke and tick == 6) then countdown:reset() end
    if mv.key_pressed(mv.KEY_SPACE) or (smoke and (tick == 2 or tick == 4)) then
      if countdown:paused() then countdown:resume() else countdown:pause() end
    end
    local elapsed = countdown:elapsed()
    local remaining = countdown:remaining()
    local status = countdown:finished() and "finished" or countdown:paused() and "paused" or "running"
    local display = ("%.1f s elapsed, %.1f s left (%s)"):format(elapsed / 1000, remaining / 1000, status)
    if display ~= previous then print(display); previous = display end
    if smoke and countdown:finished() then return end
    mv.frame()
  end
end)

mv.start(function()
  StartCountdown()
  Controls()
end)
