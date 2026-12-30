-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local function wait_for(predicate)
    for _ = 1, 120 do
        if predicate() then return end
        mv.frame()
    end
    error("window manager did not apply the requested state")
end

local task = mv.process(function()
    wait_for(mv.window_focused)
    mv.window_minimize()
    wait_for(function()
        return mv.window_state() == "minimized" and not mv.window_focused()
    end)
    local tick = mv.game_ticks()
    for _ = 1, 3 do
        mv.frame()
        assert(not mv.window_focused() and mv.window_state() == "minimized")
    end
    assert(mv.game_ticks() == tick + 3)
    mv.window_restore()
    wait_for(function() return mv.window_state() == "normal" end)
    print("window focus and scheduling verified")
end)

return {title = "Window focus test", init = function() task() end}
