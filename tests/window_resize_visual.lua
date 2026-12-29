-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local observer_running = true
local observed = {}
local cleared = {}

local observer = mv.process(function()
    local awaiting_clear
    while observer_running do
        mv.frame()
        if observer_running and mv.window_resized() then
            local width, height = mv.window_size()
            local key = width .. "x" .. height
            observed[key] = true
            awaiting_clear = key
            assert(mv.window_resized(), "resize snapshot reads must not consume the event")
        elseif awaiting_clear then
            cleared[awaiting_clear] = true
            awaiting_clear = nil
        end
    end
end)

local function wait_for_size(expected_width, expected_height)
    for _ = 1, 120 do
        local width, height = mv.window_size()
        if width == expected_width and height == expected_height then return true end
        mv.frame()
    end
    return false
end

local function wait_for_observer(flag, width, height)
    local key = width .. "x" .. height
    for _ = 1, 120 do
        if flag[key] then return true end
        mv.frame()
    end
    return false
end

local function wait_for_resize(width, height)
    for _ = 1, 120 do
        if mv.window_resized() then
            local observed_width, observed_height = mv.window_size()
            if observed_width == width and observed_height == height then
                assert(mv.window_resized(), "resize snapshot reads must not consume the event")
                return true
            end
        end
        mv.frame()
    end
    return false
end

local exercise_resize = mv.process(function()
    mv.set_window_size(200, 140)
    assert(wait_for_size(200, 140), "window manager did not apply the first size")
    assert(wait_for_resize(200, 140), "first resize snapshot was not observed")
    assert(wait_for_observer(observed, 200, 140), "observer missed first resize snapshot")
    for _ = 1, 120 do
        mv.frame()
        if not mv.window_resized() then break end
    end
    assert(not mv.window_resized(), "first resize snapshot did not clear on a later tick")
    assert(wait_for_observer(cleared, 200, 140), "observer did not see first snapshot clear")

    assert(wait_for_size(240, 180), "window manager did not apply the external size")
    assert(wait_for_observer(observed, 240, 180), "observer missed external resize snapshot")
    assert(wait_for_observer(cleared, 240, 180), "observer did not see external snapshot clear")
    observer_running = false
end)

return {
    title = "Lua window resize",
    width = 160,
    height = 120,
    init = function()
        assert(mv.window_mode() == mv.WINDOW_MODE_WINDOWED)
        observer()
        exercise_resize()
    end,
}
