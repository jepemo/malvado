-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
-- Supply a held arrow independently of the desktop window's focus.
mv.key = function(key)
  return key == mv.KEY_RIGHT and mv.debug.stats().tick.actual >= 8
end
return dofile("examples/collision_debugger/main.lua")
