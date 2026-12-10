-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
require("malvado.compat.legacy").import_globals()
local image, sheet

local function visual_actor(x, blend, opacity)
  return process(function(self)
    self.graph = image
    self.x, self.y = x, opacity == 0 and 40 or 22
    if blend then
      self.alpha = opacity or 0.5
      self.tint = {120, 200, 80, 255}
      self.blend = blend
    end
    for _ = 1, 40 do frame() end
  end)
end

local task = process(function(self)
  self.graph = image
  self.x, self.y = 14, 14
  frame()
  assert(self.width == 8 and self.height == 8)
  for _ = 1, 14 do frame() end
  self.fpg = sheet
  self.fpgIndex = 3
  self.x, self.y = 10, 10
  frame()
  assert(self.width == 0 and self.height == 0)
  for _ = 1, 19 do frame() end
end)
mv.start(function()
  image = load_image("fixtures/red.png")
  sheet = fpg("fixtures/red.png", "image", 1, 2)
  clear_screen {80, 100, 120, 255}
  assert(not pcall(fpg, "fixtures/red.png", "image", 3, 2))
  assert(not pcall(fpg, "fixtures/red.png", "directory"))
  assert(not pcall(fpg, "fixtures/red.png", "image\0x", 1, 2))
  visual_actor(14, "alpha")()
  visual_actor(30, "add")()
  visual_actor(46, "multiply")()
  visual_actor(58)()
  visual_actor(14, "add", 0)()
  task()
end, {width = 64, height = 64, title = "Legacy graphics test"})
