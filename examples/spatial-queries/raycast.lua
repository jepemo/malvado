-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local function point(x, y) return {x = x, y = y} end
local circle = mv.collision.circle {radius = 25}
local at = point(150, 100)
local world = mv.world.create()
world:add_rect {x = 220, y = 55, width = 8, height = 100}
local Target = mv.process(function() while true do mv.frame() end end)
local Draw = mv.process(function()
    local from, to = point(30, 100), point(310, 100)
    local wall = assert(world:raycast(from, to))
    local actor = assert(mv.process.raycast(from, to, {type = Target}))
    assert(wall.fraction < actor.fraction)
    for _ = 1, 180 do
        mv.draw_circle {x = at.x, y = at.y, radius = 25, filled = false}
        mv.draw_rect {x = 220, y = 55, width = 8, height = 100}
        for _, ray in ipairs({{30, 90}, {30, 125}, {30, 135}, {150, 100}}) do
            local start, finish = point(ray[1], ray[2]), point(200, ray[2])
            local hit = mv.collision.raycast(circle, start, finish, at)
            mv.draw_line {x1 = start.x, y1 = start.y, x2 = hit and math.floor(hit.x) or finish.x, y2 = finish.y}
            if hit then
                mv.draw_circle {x = math.floor(hit.x), y = math.floor(hit.y), radius = 3, color = mv.colors.ORANGE}
                local dot = hit.normal_x -- The incoming unit direction is (1, 0).
                if hit.fraction > 0 then
                    mv.draw_line {x1 = math.floor(hit.x), y1 = math.floor(hit.y),
                        x2 = math.floor(hit.x + 30 * (1 - 2 * dot * hit.normal_x)),
                        y2 = math.floor(hit.y - 60 * dot * hit.normal_y), color = mv.colors.GREEN}
                end
            end
        end
        mv.draw_text {x = 15, y = 15, text = ("Wall blocks sight at %.0f px (%.2f)"):format(wall.distance, wall.fraction)}
        mv.frame()
    end
    mv.kill(actor.process)
end)
mv.start(function()
    Target {x = 280, y = 100, graph = mv.circle {radius = 10}}
    Draw()
end, {title = "Raycast Playground", width = 340, height = 180})
