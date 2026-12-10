-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local invalid_blend, invalid_started = nil, false
local actor = mv.process(function(self)
  assert(self.alpha == 0.3 and self.tint[1] == 3 and self.tint[4] == 4)
  assert(self.blend == "multiply")
  self.alpha, self.tint, self.blend = nil, nil, nil
  assert(self.alpha == 1 and self.tint[1] == 255 and self.tint[4] == 255)
  assert(self.blend == "alpha")
  for _, value in ipairs({-1, 2, "0.5", false, math.huge}) do
    assert(not pcall(function() self.alpha = value end))
    assert(self.alpha == 1)
  end
  assert(not pcall(function() self.blend = "bad" end))
  assert(self.blend == "alpha")
  assert(not pcall(function() self.blend = "add\0suffix" end))
  assert(self.blend == "alpha")
  local tint = {7, 8, 9, 10}
  self.tint = tint
  tint[1] = 200
  assert(self.tint[1] == 7 and self.tint[4] == 10)
  self.graph = mv.graphics.rect {width = 2, height = 3}
  assert(self.graph ~= nil)
  self.graph = nil
  assert(self.graph == nil)
  assert(self.alpha == 1 and self.tint[1] == 7 and self.blend == "alpha")
  assert(not pcall(invalid_blend, {blend = "alpha\0suffix"}))
  mv.frame()
  assert(not invalid_started)
  assert(self.alpha == 1 and self.tint[1] == 7 and self.blend == "alpha")
end)
local defaulted = mv.process(function(self)
  assert(self.alpha == 0.7 and self.tint[1] == 70 and self.blend == "add")
end, {defaults = {alpha = 0.7, tint = {70, 80, 90, 100}, blend = "add"}})
invalid_blend = mv.process(function()
  invalid_started = true
end)
mv.start(function()
  local defaults_actor = defaulted()
  assert(defaults_actor.alpha == 0.7 and defaults_actor.tint[1] == 70 and defaults_actor.blend == "add")
  local tint = {3, 2, 1, 4}
  local spawned = actor {alpha = 0.3, tint = tint, blend = "multiply"}
  tint[1] = 99
  assert(spawned.alpha == 0.3 and spawned.tint[1] == 3 and spawned.blend == "multiply")
end)
