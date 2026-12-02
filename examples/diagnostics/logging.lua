-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

-- Show each severity, then move the threshold while the game is running.
local levels = {"trace", "debug", "info", "warn", "error"}
for index, level in ipairs(levels) do
  mv.set_log_level(level)
  mv.log(level, "visible at threshold " .. mv.log_level())
  if index > 1 then
    mv.log(levels[index - 1], "filtered below threshold " .. mv.log_level())
  end
end

mv.set_log_level("off")
mv.log("error", "filtered by off; this is not a Lua error")
print("Logging threshold:", mv.log_level())

-- Lua errors use pcall. They are separate from diagnostic log records.
local ok, message = pcall(error, "caught Lua error")
assert(not ok)
print("pcall caught:", message)

mv.set_log_level("info")
local stats = mv.debug_stats()
print("Runtime:", stats.runtime.id)
print("Ticks:", stats.tick.actual, "Processes:", stats.processes.total)
