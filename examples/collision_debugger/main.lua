-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local world = mv.world_create()
mv.world_add_rect(world, {x = 285, y = 130, width = 34, height = 220})

local viewport = mv.graphics.region {x = 0, y = 0, width = 640, height = 480}
local camera = mv.camera_create {viewport = viewport}
local Player = mv.process(function(self)
  self.world = world
  self.graph = mv.graphics.rect {width = 38, height = 38, color = {70, 190, 245}}
  self.collider = mv.collision.circle {radius = 28}
  while true do
    if mv.key(mv.KEY_LEFT) then self.x = self.x - 2 end
    if mv.key(mv.KEY_RIGHT) then self.x = self.x + 2 end
    if mv.key(mv.KEY_UP) then self.y = self.y - 2 end
    if mv.key(mv.KEY_DOWN) then self.y = self.y + 2 end
    mv.camera_set(camera, self.x - 320, self.y - 240)
    mv.draw_text {text = "Arrows move | C colliders | B bounds | P pivots | Esc exits",
      x = 12, y = 12, size = 16}
    mv.draw_rect {x = 285, y = 130, width = 34, height = 220, color = {255, 165, 70}}
    if mv.key_pressed(mv.KEY_C) then
      mv.debug.set {colliders = not mv.debug.config().colliders}
    end
    if mv.key_pressed(mv.KEY_B) then
      mv.debug.set {bounds = not mv.debug.config().bounds}
    end
    if mv.key_pressed(mv.KEY_P) then
      mv.debug.set {pivots = not mv.debug.config().pivots}
    end
    if mv.key(mv.KEY_ESCAPE) then mv.kill(self) end
    mv.frame()
  end
end)

local Auto = mv.process(function(self)
  self.graph = mv.graphics.circle {radius = 20, color = {240, 150, 70}}
  while true do
    self.x = 420 + math.sin(mv.debug.stats().tick.actual / 30) * 70
    mv.frame()
  end
end)

local game = {width = 640, height = 480, title = "Collision debugger",
  debug = {colliders = true, world = true}}
function game.init()
  Player {x = 320, y = 240}
  Auto {x = 420, y = 240}
end
return game
