-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local spawn = mv.process(function() error("process must not run") end)
-- These two fields plus children_attached and fps fill the four hash slots.
local actor = spawn {first = true, second = true}
local shape = mv.collision.circle {radius = 2}
local function assign(process, value) process.collider = value end

-- Forbid Lua allocations as soon as the first native graphics allocation
-- succeeds. A write to the full Lua table must already have been staged.
test_arm_lua_after_graphics()
local ok, err = pcall(assign, actor, shape)
assert(test_disarm(), "expected a native allocation")
assert(ok, err)
assert(actor.collider == shape)

actor.collider = false
assert(actor.collider == false)
actor.collider = nil
assert(actor.collider == nil)

assert(mv.kill(actor))
mv.start(function() end)
test_report(true)
