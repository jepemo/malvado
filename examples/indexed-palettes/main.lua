-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")

local source = mv.palette_create({mv.rgb(220, 48, 48), mv.rgb(245, 205, 55), mv.rgb(55, 100, 220)})
local shared = source:clone()
local cool = source:clone()
cool:set(0, mv.rgb(40, 220, 210))
cool:set(1, mv.rgb(90, 160, 255))
cool:set(2, mv.rgb(180, 90, 255))

local eras = {source, cool, shared}
local elapsed = 0
local phase = 0
local function actor()
    return mv.process(function(self)
        while true do
            mv.frame()
        end
    end)
end

local left, middle, right = actor(), actor(), actor()
local Demo = mv.process(function(self)
    while not mv.key(mv.KEY_ESCAPE) do
        elapsed = elapsed + self.delta
        if elapsed >= 1 then
            elapsed = elapsed - 1
            phase = phase + 1
            local colors = phase % 2 == 0
                and {mv.rgb(220, 48, 48), mv.rgb(245, 205, 55), mv.rgb(55, 100, 220)}
                or {mv.rgb(255, 115, 35), mv.rgb(255, 225, 75), mv.rgb(120, 45, 25)}
            for index, color in ipairs(colors) do shared:set(index - 1, color) end
            right.palette = eras[phase % #eras + 1]
            print(("Era %d; shared palette updated"):format(phase % #eras + 1))
        end
        mv.draw_text {x = 62, y = 125, text = "shared", size = 14}
        mv.draw_text {x = 172, y = 125, text = "shared", size = 14}
        mv.draw_text {x = 282, y = 125, text = "era " .. (phase % #eras + 1), size = 14}
        mv.draw_text {x = 42, y = 160, text = "Shared colors change every second. Escape exits.", size = 13}
        mv.frame()
    end
end)

return {
    title = "Indexed image palettes",
    width = 400,
    height = 190,
    init = function()
        local sprite = mv.load_indexed_image("sprite.png", source)
        local atlas = mv.parse_atlas(sprite, [[
          {"schema":1,"kind":"graphics-library","image":"sprite.png","sprites":[
            {"id":1,"name":"step-1","x":0,"y":0,"width":16,"height":16,"pivot_x":8,"pivot_y":8},
            {"id":2,"name":"step-2","x":16,"y":0,"width":16,"height":16,"pivot_x":8,"pivot_y":8}
          ]}
        ]])
        local walk = mv.animation(atlas, {1, 2}, {fps = 4})
        left({x = 90, y = 75, size = 4, graph = walk, palette = shared})
        middle({x = 200, y = 75, size = 4, graph = walk, palette = shared})
        right = right({x = 310, y = 75, size = 4, graph = walk, palette = source})
        Demo()
    end,
}
