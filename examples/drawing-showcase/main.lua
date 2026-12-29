-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
mv.import_globals()

local draw = mv.draw
local SEE_THROUGH_RED = {255, 0, 0, 128}
local SEE_THROUGH_CYAN = {0, 255, 255, 128}
local GRAY = {128, 128, 128, 255}

local LABELS = {
    "Points and lines", "Rounded rectangles", "Circle and ellipse", "Triangles",
    "Concave polygon", "Open and closed lines", "One command, one layer", "Two commands blend",
    "Clockwise is positive", "Sectors", "Quadratic Bezier", "Cubic Bezier"
}

local ARROW = {
    {x = 20, y = 200}, {x = 80, y = 200}, {x = 80, y = 170}, {x = 140, y = 215},
    {x = 80, y = 260}, {x = 80, y = 230}, {x = 20, y = 230}
}
local ZIGZAG = {
    {x = 180, y = 200}, {x = 200, y = 170}, {x = 220, y = 200},
    {x = 240, y = 170}, {x = 260, y = 200}, {x = 280, y = 170}
}
local LOOP = {{x = 190, y = 220}, {x = 290, y = 220}, {x = 240, y = 265}}
local CROSSING = {{x = 345, y = 170}, {x = 455, y = 260}, {x = 455, y = 170}, {x = 345, y = 260}}
local QUADRATIC = {{x = 340, y = 400}, {x = 400, y = 300}, {x = 460, y = 400}}
local CUBIC = {{x = 500, y = 400}, {x = 500, y = 310}, {x = 620, y = 410}, {x = 620, y = 320}}

local Showcase = process(function(self)
    while not key(KEY_ESCAPE) do
        for i, label in ipairs(LABELS) do
            draw.text {text = label, x = 20 + (i - 1) % 4 * 160, y = 130 + (i - 1) // 4 * 150, size = 10}
        end

        for i = 0, 9 do draw.point {x = 20 + i * 12, y = 20} end
        draw.line {x1 = 20, y1 = 40, x2 = 140, y2 = 40}
        draw.line {x1 = 20, y1 = 60, x2 = 140, y2 = 60, thickness = 4}
        draw.line {x1 = 20, y1 = 85, x2 = 140, y2 = 105, thickness = 8, color = CYAN}

        draw.rect {x = 180, y = 15, width = 120, height = 45, radius = 12, color = BLUE}
        draw.rect {x = 180, y = 75, width = 120, height = 40, radius = 12, filled = false, thickness = 5, color = CYAN}

        draw.circle {x = 365, y = 65, radius = 30, filled = false, thickness = 6, color = ORANGE}
        draw.ellipse {x = 435, y = 65, radius_x = 40, radius_y = 16, angle = 60, color = GREEN}

        draw.triangle {x1 = 495, y1 = 110, x2 = 530, y2 = 20, x3 = 565, y3 = 110, color = RED}
        draw.triangle {x1 = 575, y1 = 20, x2 = 625, y2 = 20, x3 = 600, y3 = 110, filled = false, thickness = 4}

        draw.polygon {points = ARROW, color = ORANGE}
        draw.polygon {points = ARROW, filled = false, thickness = 3}

        draw.polyline {points = ZIGZAG, thickness = 3, color = CYAN}
        draw.polyline {points = LOOP, closed = true, thickness = 6, color = GREEN}

        -- The line has the same see-through color where it crosses itself.
        draw.rect {x = 340, y = 205, width = 120, height = 20}
        draw.polyline {points = CROSSING, thickness = 14, color = SEE_THROUGH_RED}

        -- These are two commands, so the second circle blends with the first.
        draw.circle {x = 535, y = 215, radius = 35, color = SEE_THROUGH_CYAN}
        draw.circle {x = 585, y = 215, radius = 35, color = SEE_THROUGH_CYAN}

        -- Angle 0 points right. A positive sweep is clockwise.
        draw.arc {x = 80, y = 360, radius = 40, start_angle = 0, sweep_angle = 120, thickness = 8, color = CYAN}
        draw.arc {x = 80, y = 360, radius = 40, start_angle = 0, sweep_angle = -120, thickness = 8, color = ORANGE}

        draw.sector {x = 240, y = 360, radius = 45, start_angle = -90, sweep_angle = 270, color = GREEN}
        draw.sector {x = 240, y = 360, radius = 45, start_angle = 180, sweep_angle = 90, filled = false, thickness = 3}

        -- The thin gray lines show the control points.
        draw.polyline {points = QUADRATIC, color = GRAY}
        draw.bezier {points = QUADRATIC, thickness = 6, color = CYAN}
        draw.polyline {points = CUBIC, color = GRAY}
        draw.bezier {points = CUBIC, thickness = 6, color = ORANGE}
        frame()
    end
end)

start(function() Showcase() end, {title = "Drawing showcase", width = 640, height = 450})
