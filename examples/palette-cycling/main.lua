-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local palette = mv.palette_create({mv.colors.BLACK, mv.colors.RED, mv.colors.ORANGE, mv.colors.YELLOW,
    mv.colors.GREEN, mv.colors.CYAN, mv.colors.BLUE, mv.colors.MAGENTA, mv.colors.WHITE})
local matrix = {
    {0, 1, 2, 3, 4, 5, 6, 7, 8},
    {1, 1, 2, 2, 3, 3, 4, 4, 5},
    {8, 7, 6, 5, 4, 3, 2, 1, 0},
}
local direction, elapsed = 1, 0
local report_rotation = false

local Display = mv.process(function(self)
    while not mv.key(mv.KEY_ESCAPE) do
        if mv.key(mv.KEY_LEFT) then direction = -1 end
        if mv.key(mv.KEY_RIGHT) then direction = 1 end
        if mv.key_pressed(mv.KEY_LEFT) or mv.key_pressed(mv.KEY_RIGHT) then report_rotation = true end
        elapsed = elapsed + self.delta
        if elapsed >= 0.15 then
            elapsed = elapsed - 0.15
            local previous = report_rotation and palette:colors()
            palette:rotate {first = 1, last = 7, steps = direction}
            if previous then
                local from = direction == 1 and 7 or 2
                assert(mv.color_to_hex(palette:get(1)) == mv.color_to_hex(previous[from + 1]))
                assert(mv.color_to_hex(palette:get(0)) == mv.color_to_hex(previous[1]))
                assert(mv.color_to_hex(palette:get(8)) == mv.color_to_hex(previous[9]))
                print(direction == 1 and "Palette rotated forward; outside slots unchanged"
                    or "Palette rotated backward; outside slots unchanged")
                report_rotation = false
            end
        end
        mv.clear_screen(mv.colors.DARK_GRAY)
        for row, indices in ipairs(matrix) do
            for column, index in ipairs(indices) do
                mv.draw_rect {x=30 + (column - 1) * 42, y=35 + (row - 1) * 48,
                    width=36, height=36, color=mv.palette_get(palette, index)}
            end
        end
        mv.draw_text {x=30, y=190, text="Only inclusive palette indexes 1..7 rotate; 0 and 8 stay fixed", size=13}
        mv.draw_text {x=30, y=218, text="Left: reverse; Right: forward; Escape: exit", size=13}
        mv.frame()
    end
end)

return {title="Palette Cycling", width=430, height=250, init=function() Display() end}
