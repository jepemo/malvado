-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local Dashboard = mv.process(function(self)
  self.fps = 5
  for _ = 1, 12 do
    local stats = mv.debug_stats()
    local rendering = stats.rendering
    local line = string.format(
      "tick %d | actors %d (sleep %d, frozen %d) | pending %d",
      stats.tick.actual, stats.processes.total, stats.processes.sleeping,
      stats.processes.frozen, stats.messages.pending)

    -- This retained text stays on screen between this process's 5 FPS updates.
    if rendering then
      mv.draw_text {text = line, x = 16, y = 20, size = 16}
      mv.draw_text {
        text = "retained commands " .. tostring(rendering.retained_commands),
        x = 16, y = 48, size = 16,
      }
    else
      print(line)
    end
    mv.frame()
  end
  mv.signal(self.sleeper, "kill")
  mv.signal(self.frozen, "kill")
end)

local Actor = mv.process(function(self)
  while true do mv.frame() end
end)

mv.start(function()
  local sleeper = Actor()
  local frozen = Actor()
  mv.signal(sleeper, "sleep")
  mv.signal(frozen, "freeze")
  -- Keep messages queued so the dashboard can show the pending-message gauge.
  mv.send(sleeper, "waiting for wakeup")
  Dashboard {sleeper = sleeper, frozen = frozen}
end, {title = "Diagnostics dashboard", width = 480, height = 100})
