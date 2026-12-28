-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
-- Run the real pixel editor with scripted input. See pixel_editor_example.c.

local mv = require("malvado")
local path = assert(os.getenv("MALVADO_PIXEL_EDITOR_PNG"))
local tick = 1
local checks = 0
local original_frame = mv.frame
local script = {
    {x = 105, y = 205, paint = true},
    {x = 105, y = 205, key = mv.KEY_X},
    {x = 105, y = 205, key = mv.KEY_C},
    {x = 305, y = 5, key = mv.KEY_SPACE},
    {x = -1, y = -1, key = mv.KEY_S},
    {x = -1, y = -1, key = mv.KEY_U},
    {x = 305, y = 5, key = mv.KEY_S},
    {x = 305, y = 5, key = mv.KEY_ESCAPE},
}

local function expect(colors)
    local image = mv.load_image(path, {mutable = true})
    assert(image:size() == 32)
    for _, item in ipairs(colors) do
        local actual = image:get_pixel(item[1], item[2])
        for channel = 1, 4 do assert(actual[channel] == item[3][channel], "saved pixel") end
    end
    assert(os.remove(path))
    checks = checks + 1
end

mv.mouse_position = function() return script[tick].x, script[tick].y end
mv.mouse_button = function() return script[tick].paint or false end
mv.key_pressed = function(key) return script[tick].key == key end
mv.key = function(key) return script[tick].key == key end
mv.frame = function()
    if tick == 5 then
        expect({{30, 0, mv.colors.ORANGE}, {0, 0, mv.colors.BLACK}, {10, 20, mv.colors.BLACK}})
    elseif tick == 7 then
        expect({{30, 0, mv.colors.BLACK}, {0, 0, mv.colors.CYAN}, {1, 0, mv.colors.WHITE}, {10, 20, mv.colors.ORANGE}})
        assert(checks == 2)
    end
    tick = tick + 1
    return original_frame()
end

return dofile(assert(os.getenv("MALVADO_PIXEL_EDITOR_SOURCE")))
