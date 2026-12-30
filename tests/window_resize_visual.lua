-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local observer_running = true
local observed = {}
local cleared = {}
local image, music

local hud = mv.process(function()
    while observer_running do
        mv.draw_image {image = image, x = 16, y = 8}
        mv.frame()
    end
end)

local followed = mv.process(function(self)
    self.graph = mv.circle {radius = 5, color = mv.rgb(0, 255, 0)}
    mv.camera_follow(self)
    while observer_running do mv.frame() end
end)

local observer = mv.process(function()
    local awaiting_clear
    while observer_running do
        mv.frame()
        if observer_running and mv.window_resized() then
            local width, height = mv.window_size()
            local key = width .. "x" .. height
            observed[key] = mv.game_ticks()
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

    assert(wait_for_resize(240, 180), "second reader missed external resize snapshot")
    local tick = mv.game_ticks()
    mv.frame()
    assert(mv.game_ticks() == tick + 1 and not mv.window_resized(),
        "external snapshot must clear on the next tick")
    assert(observed["240x180"] == tick, "both readers must observe the same tick")
    mv.frame()
    assert(cleared["240x180"], "observer did not see external snapshot clear")
    local x, y = mv.camera_position()
    assert(x == 180 and y == 160, ("camera did not recenter: %s, %s"):format(x, y))
    for _ = 1, 8 do mv.frame() end
    assert(mv.music_playing(music), "music must survive resizing")
    mv.stop_music(music)
    observer_running = false
end)

return {
    title = "Lua window resize",
    width = 160,
    height = 120,
    init = function()
        assert(mv.window_mode() == mv.WINDOW_MODE_WINDOWED)
        mv.clear_screen {0, 0, 0, 255}
        image = mv.load_image("fixtures/red.png")
        music = mv.load_music("fixtures/silence.wav", {loop = true})
        mv.play_music(music)
        hud {camera = false, region = mv.region {x = 16, y = 8, width = 4, height = 8}}
        followed {x = 300, y = 250}
        observer()
        exercise_resize()
    end,
}
