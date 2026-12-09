-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local args = mv.game.args()
local rooms = {start = {checkpoint = "entrance"}, forest = {checkpoint = "trail"}}
local name = args[1] or "start"
local room = assert(rooms[name], "Unknown room: " .. name)
local checkpoint = args[2] or room.checkpoint

return {
  init = function()
    print("Room: " .. name .. ", checkpoint: " .. checkpoint)
  end,
}
