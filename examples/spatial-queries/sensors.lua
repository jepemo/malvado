-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local circle = mv.collision.circle {radius = 55}
local box = mv.collision.rect {width = 110, height = 42}
local Target = mv.process(function() while true do mv.frame() end end)
local Sensor = mv.process(function(self)
    local area = circle
    for tick = 1, 180 do
        local pulse = mv.key_pressed(mv.KEY_SPACE)
        if pulse then area = area == circle and box or circle end
        local at = {x = 140, y = 100, angle = tick, type = Target, exclude = self}
        local hits = mv.process.query(area, at)
        if area == circle then
            mv.draw_circle {x = at.x, y = at.y, radius = 55, filled = false}
        else
            local angle = math.rad(at.angle)
            local corners = {}
            for i, p in ipairs({{-55, -21}, {55, -21}, {55, 21}, {-55, 21}}) do
                corners[i] = {math.floor(at.x + p[1] * math.cos(angle) - p[2] * math.sin(angle)),
                    math.floor(at.y + p[1] * math.sin(angle) + p[2] * math.cos(angle))}
            end
            for i, a in ipairs(corners) do
                local b = corners[i % 4 + 1]
                mv.draw_line {x1 = a[1], y1 = a[2], x2 = b[1], y2 = b[2]}
            end
        end
        for _, target in ipairs(hits) do
            if pulse then target.hp = math.max(0, target.hp - 1) end
            mv.draw_circle {x = target.x, y = target.y, radius = 12, filled = false, color = mv.colors.ORANGE}
        end
        mv.draw_text {x = 15, y = 15, text = ("Space: switch and damage | %d hits"):format(#hits)}
        mv.frame()
    end
    for _, target in ipairs(mv.find(Target)) do mv.kill(target) end
end)
mv.start(function()
    local graph = mv.circle {radius = 7}
    local sleeper = Target {x = 110, y = 97, graph = graph, hp = 5}
    local frozen = Target {x = 174, y = 93, graph = graph, hp = 5}
    Target {x = 154, y = 131, collider = mv.collision.circle {radius = 7}, hp = 5}
    mv.signal(sleeper, mv.SIGNAL_SLEEP)
    mv.signal(frozen, mv.SIGNAL_FREEZE)
    Sensor()
end, {title = "Area Damage & Sensors", width = 300, height = 180})
