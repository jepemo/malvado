-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local info = mv.game_info()
print("game version: " .. (info.version or "(none)"))

return {
    init = function()
        print("ready")
    end,
}
