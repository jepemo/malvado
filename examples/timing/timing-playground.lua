-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local Watch = mv.process(function(self)
  local start_tick = mv.time.ticks()
  local wall_start = mv.time.ms()
  mv.wait(100)
  local span = mv.time.ticks() - start_tick
  assert(span == (self.fps == 17 and 8 or 6))
  assert(self.delta == span / 60)
  print(("%d fps: tick %d, %.2f game ms, %.3f delta seconds, %.2f wall ms")
    :format(self.fps, mv.time.ticks(), mv.time.game_ms(), self.delta, mv.time.ms() - wall_start))
end)
mv.start(function()
  Watch {fps = 60}
  Watch {fps = 17}
end)
