-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local world = mv.world_create()
local wall = {x = 360, y = 130, width = 34, height = 220}
mv.world_add_rect(world, wall)

local Auto = mv.process(function(self)
  self.graph = mv.graphics.circle {radius = 20, color = {240, 150, 70}}
  while true do mv.frame() end
end)

local Player = mv.process(function(self)
  self.world = world
  self.graph = mv.graphics.rect {width = 38, height = 38, color = {70, 190, 245}}
  self.collider = mv.collision.circle {radius = 28}
  mv.camera_follow(self)
  mv.write {text = "Arrows move | C colliders | B bounds | P pivots | Esc exits",
    x = 12, y = 12, font = mv.font {size = 16}}
  -- The child ends with the player. Both use the main camera.
  Auto {x = 455, y = 240}

  while not mv.key_pressed(mv.KEY_ESCAPE) do
    local dx = (mv.key(mv.KEY_RIGHT) and 3 or 0) - (mv.key(mv.KEY_LEFT) and 3 or 0)
    local dy = (mv.key(mv.KEY_DOWN) and 3 or 0) - (mv.key(mv.KEY_UP) and 3 or 0)
    mv.world_move(dx, dy)
    mv.draw_rect {x = wall.x, y = wall.y, width = wall.width, height = wall.height,
      color = {105, 80, 60}}
    if mv.key_pressed(mv.KEY_C) then
      mv.debug.set {colliders = not mv.debug.config().colliders}
    end
    if mv.key_pressed(mv.KEY_B) then
      mv.debug.set {bounds = not mv.debug.config().bounds}
    end
    if mv.key_pressed(mv.KEY_P) then
      mv.debug.set {pivots = not mv.debug.config().pivots}
    end
    mv.frame()
  end
end)

local game = {width = 640, height = 480, title = "Collision debugger",
  debug = {colliders = true, world = true}}
function game.init()
  mv.clear_screen {25, 30, 45}
  Player {x = 240, y = 240}
end
return game
