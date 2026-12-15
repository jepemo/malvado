-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local timer, creator, sleeper
local count = 0
local function check_retained_draw()
  local rendering = mv.debug.stats().rendering
  if rendering then assert(rendering.retained_commands == 1) end
end
local Sleep = mv.process(function(self)
  mv.draw_circle {x = 10, y = 10, radius = 4}
  wait(50)
  assert(mv.time.ticks() == 7 and self.delta == 6 / 60)
  count = count + 1
end)
local Signals = mv.process(function()
  mv.frame()
  check_retained_draw()
  mv.signal(sleeper, mv.SIGNAL_FREEZE)
  wait(50)
  assert(mv.status(sleeper) == mv.STATUS_FROZEN)
  check_retained_draw()
  mv.wait(1)
  mv.signal(sleeper, mv.SIGNAL_WAKEUP)
end)
local Maker = mv.process(function()
  timer = mv.timer.create(50)
end)
local Watch = mv.process(function(self)
  assert(self.delta == 0 and mv.time.ticks() == 1)
  assert(mv.time.game_ms() == 1000 / 60)
  assert(not pcall(wait, "1"))
  assert(not pcall(wait, math.huge))
  local ok = coroutine.resume(coroutine.create(function() wait(5) end))
  assert(not ok)
  wait(0)
  assert(mv.time.ticks() == 5) -- First due activation at 17 fps.
  assert(not mv.alive(creator) and timer:finished())
  assert(timer:elapsed() == 50 and timer:remaining() == 0)
  timer:pause()
  assert(not timer:paused())
  timer:reset(100)
  timer:pause()
  assert(timer:paused() and timer:elapsed() == 0)
  assert(not pcall(timer.reset, timer, -1) and timer:paused())
  self.fps = 60
  mv.process.wait(16.7)
  assert(mv.time.ticks() == 7 and self.delta == 2 / 60)
  assert(timer:elapsed() == 0)
  timer:resume()
  wait(100)
  assert(mv.time.ticks() == 13 and timer:finished())
  assert(not pcall(mv.process(function() end, {defaults = {timer = timer}})))
  count = count + 1
end)
wait = false
assert(not pcall(mv.import_globals))
assert(game_ticks == nil)
wait = nil
mv.import_globals()
mv.import_globals()
assert(wait == mv.process.wait and time_ms == mv.time.ms)
local before = mv.time.ms()
mv.start(function()
  assert(mv.time.ticks() == 0 and mv.time.game_ms() == 0)
  assert(not pcall(wait, 0))
  assert(timer_create(0):finished())
  creator = Maker()
  Watch {fps = 17}
  sleeper = Sleep {fps = 30}
  Signals()
end)
assert(count == 2 and mv.time.ms() >= before)
