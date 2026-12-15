-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local world = mv.world.create()
local door = world:add_rect {x = 115, y = 60, width = 14, height = 80}
world:add_rect {x = 190, y = 30, width = 28, height = 20}
local circle = mv.collision.circle {radius = 6}
local Draw = mv.process(function()
    local state = 0
    for _ = 1, 180 do
        if mv.key_pressed(mv.KEY_SPACE) then
            if state == 0 then world:update_rect(door, {x = 165}) end
            if state == 1 then world:remove_rect(door) end
            state = state + 1
        end
        local ray = world:raycast({x = 20, y = 100}, {x = 250, y = 100})
        local sweep = world:sweep(circle, {x = 20, y = 100, dx = 230, dy = 0})
        local overlap = world:overlap_all(circle, {x = state == 0 and 120 or 170, y = 100})
        for _, rect in ipairs(world:rects()) do
            mv.draw_rect {x = rect.x, y = rect.y, width = rect.width, height = rect.height, filled = false}
            mv.draw_text {x = rect.x, y = rect.y, text = tostring(rect.id)}
        end
        mv.draw_line {x1 = 20, y1 = 100, x2 = ray and math.floor(ray.x) or 250, y2 = 100}
        mv.draw_circle {x = math.floor(20 + 230 * sweep.fraction), y = 100, radius = 6, color = mv.colors.ORANGE}
        mv.draw_text {x = 12, y = 12, text = ("Space: slide/remove door | %d overlaps"):format(#overlap)}
        mv.frame()
    end
end)
mv.start(function() Draw() end, {title = "Dynamic World", width = 330, height = 165})
