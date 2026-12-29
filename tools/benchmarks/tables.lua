-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local ticks = 600
local times, numbers, live = {}, {}, {}

local worker = mv.process(function()
  for i = 1, 200000 do numbers[i] = i end
  for tick = 1, ticks do
    local start = os.clock()
    local sum = 0
    for i = 1, #numbers, 4 do
      sum = sum + numbers[i]
      numbers[i] = sum % 1000
    end
    -- Replace old tables, so the garbage collector has work in every tick.
    for i = 1, 3000 do
      live[(tick * 3000 + i) % 60000 + 1] = {x = i, y = tick, tag = "e" .. i}
    end
    times[tick] = (os.clock() - start) * 1000
    mv.frame()
  end
end)
mv.start(function() worker() end)

assert(#times == ticks)
local total = 0
for _, value in ipairs(times) do total = total + value end
table.sort(times)
collectgarbage()
collectgarbage()
print(string.format("ticks=%d total_ms=%.1f p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f live_kib=%.0f",
  ticks, total, times[ticks * 0.5], times[ticks * 0.95], times[ticks * 0.99], collectgarbage("count")))
