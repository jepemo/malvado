-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local palette = mv.palette_create({mv.colors.RED, mv.colors.GREEN, mv.colors.BLUE, mv.colors.WHITE})
local clone = mv.palette_clone(palette)
local selected = 0

local Editor = mv.process(function()
    while not mv.key(mv.KEY_ESCAPE) do
        if mv.key(mv.KEY_LEFT) then selected = (selected - 1) % mv.palette_size(palette) end
        if mv.key(mv.KEY_RIGHT) then selected = (selected + 1) % mv.palette_size(palette) end
        local original = mv.palette_get(palette, selected)
        if mv.key(mv.KEY_R) then original = mv.rgb(255, 0, 0) end
        if mv.key(mv.KEY_G) then original = mv.rgb(0, 255, 0) end
        if mv.key(mv.KEY_B) then original = mv.rgb(0, 0, 255) end
        if mv.key(mv.KEY_W) then original = mv.colors.WHITE end
        mv.palette_set(palette, selected, original)
        local copy = mv.palette_colors(palette)
        local nearest = mv.palette_find(palette, mv.colors.ORANGE)
        if mv.key_pressed(mv.KEY_G) then
            print(string.format("Edited %d: %s; clone: %s; nearest orange: %d", selected,
                mv.color_to_hex(palette:get(selected)), mv.color_to_hex(clone:get(selected)), nearest))
        end
        mv.clear_screen(mv.colors.DARK_GRAY)
        for i, color in ipairs(copy) do
            local x = 20 + (i - 1) * 80
            mv.draw_rect {x=x, y=35, width=60, height=60, color=color}
            mv.draw_rect {x=x, y=105, width=60, height=16, color=mv.palette_get(clone, i - 1)}
            mv.draw_text {x=x, y=10, text=string.format("Lua %d / API %d", i, i - 1), size=11}
        end
        mv.draw_text {x=20, y=145, text=string.format("Selected zero-based index: %d; copied array uses Lua slots 1..%d", selected, #copy), size=13}
        mv.draw_text {x=20, y=170, text=string.format("Nearest orange entry: %s", tostring(nearest)), size=13}
        mv.draw_text {x=20, y=205, text="Left/right select; R/G/B/W edit; C copies selected to next; Escape exits", size=12}
        if mv.key(mv.KEY_C) then mv.palette_set(palette, (selected + 1) % #copy, original) end
        mv.frame()
    end
end)

return {title="Palette Editor", width=390, height=240, init=function() Editor() end}
