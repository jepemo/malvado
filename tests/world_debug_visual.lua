-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")

-- One shared collision world retained by two processes, and one process whose
-- world field is not a world (the overlay must skip it silently).
local world = mv.world_create()
mv.world_add_rect(world, {x = 12, y = 20, width = 8, height = 4})

local Walker = mv.process(function(self)
  self.world = world
  while true do mv.frame() end
end)

local Drone = mv.process(function(self)
  self.world = world
  while true do mv.frame() end
end)

local NotAWorld = mv.process(function(self)
  self.world = 7
  while true do mv.frame() end
end)

mv.start(function()
  Walker {x = 30, y = 36, graph = mv.graphics.rect {width = 4, height = 4, color = {255, 0, 0}}}
  Drone {x = 10, y = 50}
  NotAWorld {x = 2, y = 2}
end, {width = 64, height = 64, title = "Managed world overlay",
  debug = {world = true, stats = true}})
