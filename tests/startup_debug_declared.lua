-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

return {
  debug = {world = true, pivots = true},
  init = function()
    local mv = require("malvado")
    local config = mv.debug_config()
    assert(config.world and config.pivots)
    assert(not config.fps and not config.stats)
  end,
}
