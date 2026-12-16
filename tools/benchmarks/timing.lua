-- Malvado 2; SPDX-License-Identifier: Apache-2.0
-- Run headless. Measure wall time around deterministic timer and wait work.
local mv = require("malvado")
local timer_count, waiter_count = 100000, 1000
local completed = 0
local Waiter = mv.process(function()
  mv.wait(1000)
  assert(mv.time.ticks() == 61)
  completed = completed + 1
end)
local timers = {}
collectgarbage("collect")
local lua_kib = collectgarbage("count")
local begin = mv.time.ms()
for i = 1, timer_count do timers[i] = mv.timer.create(1000) end
local created = mv.time.ms()
local timer_kib = collectgarbage("count") - lua_kib
local WaitMonitor = mv.process(function()
  mv.wait(1000)
  assert(completed == waiter_count)
end)
mv.start(function()
  for _ = 1, waiter_count do Waiter() end
  WaitMonitor()
end)
local waited = mv.time.ms()
for i = 1, timer_count do assert(timers[i]:finished()) end
local queried = mv.time.ms()
print(("%d timers: %.2f ms create, %.2f ms query, %.0f KiB Lua heap; %d waiters: %.2f ms including spawn and 61 ticks")
  :format(timer_count, created - begin, queried - waited, timer_kib, waiter_count, waited - created))
