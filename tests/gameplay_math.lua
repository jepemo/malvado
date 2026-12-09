local mv = require("malvado")

local function near(a, b)
  assert(math.abs(a - b) < 1e-10, string.format("expected %s, got %s", b, a))
end

near(mv.lerp(2, 6, .25), 3)
near(mv.inverse_lerp(10, 0, 5), .5)
near(mv.clamp(3, 5, 5), 5)
near(mv.wrap(-1.25, 0, 3), 1.75)
near(mv.remap(15, 10, 20, 100, 0), 50)
near(mv.approach(1, 8, 2), 3)
near(mv.normalize_angle(-720), 0)
near(mv.lerp_angle(350, 10, .5), 0)
near(mv.angle_difference(10, 350), -20)
near(mv.angle_towards(350, 10, 5), 355)
assert(mv.lerp(1, 1e-20, 1) == 1e-20)
assert(mv.remap(1, 0, 1, 1, 1e-20) == 1e-20)
assert(mv.wrap(2^54, 1, 4) == 1)
near(mv.angle_towards(-2e-14, 180, 1), 359)
local dx, dy = mv.displacement(90, 2)
near(dx, 0); near(dy, 2)
near(mv.distance({x = 0, y = 0}, {x = 3, y = 4}), 5)
near(mv.angle_between({x = 0, y = 0}, {x = 0, y = 1}), 90)
dx, dy = mv.direction({x = 0, y = 0}, {x = 3, y = 4})
near(dx, .6); near(dy, .8)

for _, call in ipairs({
  function() mv.inverse_lerp(1, 1, 2) end,
  function() mv.clamp(1, 2, 1) end,
  function() mv.wrap(1, 2, 2) end,
  function() mv.approach(1, 2, -1) end,
  function() mv.lerp("1", 2, 3) end,
  function() mv.distance({x=0,y=0}, {x=0}) end,
}) do assert(not pcall(call)) end

local Target = mv.process(function(self)
  while true do mv.frame() end
end)
local target_handle, outside_handle, completed
local Actor = mv.process(function(self)
  -- The initializer's explicit operation runs outside any active process.
  near(outside_handle.x, 2); near(outside_handle.y, 3)
  self.x, self.y, self.angle = 0, 0, 90
  self.collider = mv.collision.circle {radius = .5}
  local target = Target({x = 8, y = 2, collider = mv.collision.circle {radius = .5}})
  target_handle = target
  assert(not pcall(mv.move_towards, {}, 1))
  assert(not pcall(mv.turn_towards, target, {}))

  -- Methods never reinterpret their receiver as a contextual target.
  assert(not pcall(target.move_towards, target, 12))
  assert(not pcall(target.turn_towards, target, nil))
  assert(not pcall(target.turn_towards, target, 4))
  assert(not pcall(target.distance, target))
  assert(not pcall(target.angle_between, target))
  assert(not pcall(target.direction, target))
  near(self.x, 0); near(self.y, 0); near(self.angle, 90)
  near(target.x, 8); near(target.y, 2); near(target.angle, 0)
  mv.turn_towards(target, nil)
  near(self.angle, mv.angle_between(self, target))
  near(target.angle, 0)
  self.angle = 90

  -- Only the scheduled coroutine can use contextual forms. An explicit
  -- receiver still works in a nested coroutine.
  local ok, err = coroutine.resume(coroutine.create(function()
    assert(not pcall(mv.move, 1, 2))
    assert(not pcall(mv.move_towards, target, 1))
    assert(not pcall(mv.turn_towards, target, nil))
    assert(not pcall(mv.distance, target))
    target:move(.25, 0)
    near(target:distance({x = 8, y = 2}), .25)
    target:move_towards({x = 8, y = 2}, 1)
  end))
  assert(ok, err)
  near(self.x, 0); near(self.y, 0); near(self.angle, 90)

  mv.advance(2)
  near(self.x, 0); near(self.y, 2)
  mv.advance(1, nil)
  near(self.y, 3)
  self:advance(1)
  near(self.y, 4)
  mv.move(self, 3, -1)
  near(self.x, 3); near(self.y, 3)

  -- A process target plus a distance is contextual, not an explicit origin.
  mv.move_towards(target, 1)
  near(self.x, 3 + 5 / math.sqrt(26)); near(self.y, 3 - 1 / math.sqrt(26))
  mv.move_towards(self, target, 10)
  mv.move_towards(self, {x = 8, y = 2}, 10)
  near(mv.distance(self, target), 0)

  -- Each query accepts both point handles and coordinate tables independently.
  local origin, point = {x = 0, y = 0}, {x = 3, y = 4}
  near(mv.distance(self, target), 0)
  near(mv.distance(self, point), math.sqrt(29))
  near(mv.distance(origin, target), math.sqrt(68))
  near(mv.distance(origin, point), 5)
  near(mv.distance(target), 0)
  near(mv.distance(point), math.sqrt(29))
  near(self:distance(target), 0)
  near(mv.process.distance(self, target), 0)
  near(mv.angle_between(origin, point), 53.13010235415598)
  near(mv.angle_between(origin, target), 14.036243467926479)
  near(mv.angle_between(self, point), 158.19859051364818)
  near(mv.angle_between(self, target), 0)
  local x, y = mv.direction(origin, point)
  near(x, .6); near(y, .8)
  x, y = mv.direction(origin, target)
  near(x, 8 / math.sqrt(68)); near(y, 2 / math.sqrt(68))
  x, y = mv.direction(self, point)
  near(x, -5 / math.sqrt(29)); near(y, 2 / math.sqrt(29))
  x, y = mv.direction(self, target)
  near(x, 0); near(y, 0)

  -- Contextual and explicit target forms accept nil for their optional limit.
  mv.turn_towards(target)
  mv.turn_towards(target, nil)
  mv.turn_towards(self, target, nil)
  mv.turn_towards(self, target)
  self:turn_towards(target, 10)
  mv.turn(self, 450)
  self:turn(10)

  -- Movement updates the derived collider immediately and does not need a world.
  assert(self.world == nil)
  mv.move(self, -4, 0)
  assert(mv.process.collision(self, target) == nil)
  mv.move(self, 3.75, 0)
  assert(mv.process.collision(self, target) == target)

  -- A Lua transform override is not the native value. Reject the operation
  -- without changing either coordinate or moving the selected collider.
  self.x = "8"
  assert(mv.process.collision(self, target) == target)
  assert(not pcall(self.move, self, -4, 1))
  assert(not pcall(mv.move_towards, target, 1))
  assert(not pcall(mv.distance, self, target))
  assert(self.x == "8" and self.y == 2)
  assert(mv.process.collision(self, target) == target)
  self.x = 8
  self.angle = "90"
  assert(not pcall(mv.advance, 1))
  assert(not pcall(self.turn, self, 1))
  assert(not pcall(self.turn_towards, self, {x = 9, y = 2}))
  assert(self.x == 8 and self.y == 2 and self.angle == "90")
  self:advance(.25, 0) -- An explicit heading does not use or change the override.
  near(self.x, 8.25); near(self.y, 2)
  assert(self.angle == "90" and mv.process.collision(self, target) == target)

  self.x, self.angle = 8, 0
  self.collider = mv.collision.circle {radius = .5, offset_x = 2}
  assert(mv.process.collision(self, target) == nil)
  self:move(-2, 0)
  assert(self.x == 6 and mv.process.collision(self, target) == target)
  self:turn(90)
  assert(self.angle == 90 and mv.process.collision(self, target) == nil)

  -- Existing user fields take priority over method lookup.
  self.move = "custom"
  assert(self.move == "custom")
  completed = true
  mv.kill(outside_handle)
  mv.kill(self)
end)
local actor
mv.start(function()
  actor = Actor()
  outside_handle = Target({x = 1, y = 2})
  mv.move(outside_handle, 1, 1)
end)
assert(completed)
assert(not mv.alive(actor))
assert(not pcall(mv.distance, target_handle, {x = 0, y = 0}))
