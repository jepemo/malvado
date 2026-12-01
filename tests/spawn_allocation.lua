-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local defaults = {nested = {value = 12}, graph = mv.graphics.circle {radius = 2}}
local process = mv.process(function() error("process must not run") end, {defaults = defaults})
local weak = setmetatable({}, {__mode = "v"})
local payload = {}
local fields = {payload = payload, camera = false}
weak[1] = payload

test_arm()
local ok, handle = pcall(process, fields)
test_disarm()
assert(fields.payload == payload and defaults.nested.value == 12)
fields, payload = nil, nil
if not ok then
  collectgarbage("collect")
  collectgarbage("collect")
  assert(weak[1] == nil, "failed spawn retained input")
  assert(#mv.snapshot().processes == 0, "failed spawn left a process")
  handle = process()
end
assert(handle.id == 1, "failed spawn consumed a process ID")
local blank = mv.process(function() error("process must not run") end)()
local function set_collider(value) blank.collider = value end
for _, value in ipairs({false, mv.collision.circle {radius = 2}}) do
  test_arm_graphics()
  local updated, err = pcall(set_collider, value)
  test_disarm()
  assert(not updated and err:find("out of memory", 1, true))
  assert(blank.collider == nil, "failed collider update changed the field")
end
blank.collider = false
assert(blank.collider == false)
assert(mv.kill(blank))
assert(mv.kill(handle))
mv.start(function() end)
assert(#mv.snapshot().processes == 0)
test_report(ok)
