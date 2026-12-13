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

local Display = mv.process(function(self)
    while not mv.key(mv.KEY_ESCAPE) do
        if mv.key(mv.KEY_LEFT) then direction = -1 end
        if mv.key(mv.KEY_RIGHT) then direction = 1 end
        elapsed = elapsed + self.delta
        if elapsed >= 0.15 then
            elapsed = elapsed - 0.15
            mv.palette_rotate(palette, {first = 1, last = 7, steps = direction})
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
