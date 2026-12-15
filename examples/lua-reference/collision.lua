-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local zone = {x = 10, y = 10, width = 16, height = 16}
local neighbor = {x = 20, y = 20, width = 8, height = 8}
assert(mv.rect_overlaps(zone, neighbor))
assert(mv.rect_contains(zone, 12, 12))
assert(not mv.rect_contains(zone, 26, 12))
print("Rectangle tests passed")

local circle = mv.collision.circle {radius = 8}
local box = mv.collision.rect {width = 20, height = 12}
assert(mv.collision.overlap(circle, box, {a = {x = 12}}))
assert(not mv.collision.overlap(circle, box, {a = {x = 40}}))
print("Shape tests passed")

local from, to = {x = -20, y = 8}, {x = 20, y = 8}
local tangent = assert(mv.collision.raycast(circle, from, to))
assert(tangent.distance == 20 and tangent.fraction == 0.5 and tangent.normal_y == 1)
assert(mv.collision.contains(circle, {x = tangent.x, y = tangent.y}))
local inside = assert(mv.collision.raycast(circle, {x = 0, y = 0}, to))
assert(inside.distance == 0 and inside.normal_x == 0 and inside.normal_y == 0)
assert(mv.collision.raycast(circle, {x = -20, y = 9}, {x = 20, y = 9}) == nil)
local reflected = {x = 40, y = 0} -- The incoming ray is parallel to the tangent.
assert(reflected.x * tangent.normal_x + reflected.y * tangent.normal_y == 0)

local target = mv.process(function()
    mv.frame()
end)

local probe = mv.process(function(self)
    local first = mv.collision(target)
    local all = self:collisions(target)
    assert(first and #all == 1 and first == all[1])
    assert(self:collision(first) == first)
    local sensed = mv.process.query(box, {x = self.x, angle = 20, type = target, exclude = self})
    assert(#sensed == 1 and sensed[1] == first)
    local sight = mv.process.raycast({x = -20, y = 0}, {x = 20, y = 0}, {exclude = self})
    assert(sight and sight.process == first)
    print("Process collision found")
end)

mv.start(function()
    target {x = 10, collider = box}
    probe {x = 12, collider = circle}
end)
