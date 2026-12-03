-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

return {
  debug = false,
  init = function()
    local mv = require("malvado")
    local config = mv.debug_config()
    for _, enabled in pairs(config) do assert(not enabled) end
  end,
}
