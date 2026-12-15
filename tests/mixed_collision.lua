-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local main
main = mv.process(function(self)
  self.graph = mv.graphics.circle {radius = 5}
  self.x = 0
  mv.frame()
  local native = mv.find(main)[2]
  assert(native and mv.process.collision(self, main) == native)
  assert(mv.process.collision(self, native) == native)
  assert(mv.process.collisions(self, main)[1] == native)
  local area = mv.collision.circle {radius = 10}
  local hits = mv.process.query(area, {type = main, exclude = self})
  assert(#hits == 1 and hits[1] == native)
  local from, to = {x = -20, y = 0}, {x = 20, y = 0}
  assert(mv.process.raycast(from, to, {type = main, exclude = self}).process == native)
  self.x = 100
  assert(mv.process.collision(self, native) == nil)
  assert(#mv.process.query(area, {exclude = native}) == 0)
  assert(mv.process.raycast(from, to, {exclude = native}) == nil)
  mv.frame()
end)
mv.start(function() main() end)
