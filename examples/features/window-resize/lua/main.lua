-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local function print_size()
    local width, height = mv.window_size()
    print(("window: %dx%d"):format(width, height))
end

local function print_state()
    print(("window state: %s, focused: %s"):format(
        mv.window_state(), tostring(mv.window_focused())))
end

local observer_active = true
local tracking_resize = false
local observer_saw_resize = false
local observer = mv.process(function()
    for _ = 1, 360 do
        mv.frame()
        if not observer_active then return end
        if tracking_resize and mv.window_resized() then
            observer_saw_resize = true
        end
    end
    observer_active = false
end)

local resize = mv.process(function()
    for _ = 1, 60 do mv.frame() end
    if mv.window_mode() == mv.WINDOW_MODE_WINDOWED then
        local positioned, x, y = pcall(mv.window_position)
        if positioned and type(x) == "number" and type(y) == "number" and
            pcall(mv.set_window_position, x + 24, y + 24) then
            pcall(mv.window_center)
        end
        pcall(mv.window_maximize)
        print_state()
        for _ = 1, 60 do mv.frame() end
        pcall(mv.window_restore)
        for _ = 1, 60 do mv.frame() end
        tracking_resize = true
        local requested, resize_error = pcall(mv.set_window_size, 640, 360)
        if not requested then
            tracking_resize = false
            observer_active = false
            print(("resize request unavailable: %s"):format(resize_error))
            print_size()
            return
        end
        local observed = false
        for _ = 1, 60 do
            mv.frame()
            if mv.window_resized() then
                observed = true
                break
            end
        end
        if not observed or not observer_saw_resize then
            print("resize snapshot was not observed by both processes")
        end
        print(("resized this tick: %s"):format(tostring(observed)))
    end
    -- Give the window system time to process the request before reading back.
    for _ = 1, 60 do mv.frame() end
    print_size()
    observer_active = false
end)

return {
    title = "Malvado Window Resize",
    width = 320,
    height = 240,
    init = function()
        mv.clear_screen({20, 30, 40})
        print_size()
        observer()
        resize()
    end,
}
