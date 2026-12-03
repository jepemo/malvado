-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

-- Loads the managed runtime but never starts a game. The debug-host
-- regression uses this to verify that a staged startup debug override is
-- consumed and does not leak into the next runner invocation.
local mv = require("malvado")
assert(mv and type(mv.frame) == "function")
