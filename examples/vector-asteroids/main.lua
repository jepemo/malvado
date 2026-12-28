-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
mv.import_globals()

local W, H = 640, 480
local ROCK_RADIUS = 40
local ROCK_SHAPE = {1, 0.75, 1, 0.85, 0.7, 1, 0.8, 0.95} -- Corner distances, in rock radii.
local score = 0

-- Get the world position of a corner. It turns and scales with the process.
local function corner(self, angle, distance)
    local dx, dy = mv.math.displacement(self.angle + angle, distance * self.size)
    return {x = math.floor(self.x + dx + 0.5), y = math.floor(self.y + dy + 0.5)}
end

local function stay_on_screen(self)
    self.x, self.y = mv.math.wrap(self.x, 0, W), mv.math.wrap(self.y, 0, H)
end

local Rock = process(function(self)
    local direction = self.angle
    while true do
        advance(1.5, direction)
        stay_on_screen(self)
        turn(1)

        local points = {}
        for i, distance in ipairs(ROCK_SHAPE) do
            points[i] = corner(self, i * 45, distance * ROCK_RADIUS)
        end
        draw_polygon {points = points, filled = false, thickness = 2}
        frame()
    end
end, {defaults = {collider = mv.collision.circle {radius = ROCK_RADIUS}}})

local Shot = process(function(self)
    for _ = 1, 60 do
        advance(8)
        stay_on_screen(self)

        local rock = collision(Rock)
        if rock then
            if rock.size == 1 then
                -- The halves must outlive this shot, so they are not attached to it.
                for side = -40, 40, 80 do
                    spawn(Rock, {x = rock.x, y = rock.y, angle = rock.angle + side, size = 0.5}, {attached = false})
                end
            end
            kill(rock)
            score = score + 1
            return
        end

        draw_circle {x = math.floor(self.x), y = math.floor(self.y), radius = 3, color = ORANGE}
        frame()
    end
end, {defaults = {collider = mv.collision.circle {radius = 3}}})

local Ship = process(function(self)
    while not collision(Rock) do
        if key(KEY_LEFT) then turn(-4) end
        if key(KEY_RIGHT) then turn(4) end
        if key(KEY_UP) then
            advance(3)
            stay_on_screen(self)
            local flame = {corner(self, 150, 14), corner(self, 180, 28), corner(self, 210, 14)}
            draw_polyline {points = flame, thickness = 3, color = ORANGE}
        end
        if key_pressed(KEY_SPACE) then Shot {x = self.x, y = self.y, angle = self.angle} end

        -- The corner at the back is inside the outline, so the polygon is concave.
        local hull = {corner(self, 0, 18), corner(self, 140, 18), corner(self, 180, 8), corner(self, 220, 18)}
        draw_polygon {points = hull, color = CYAN}
        frame()
    end
end, {defaults = {collider = mv.collision.circle {radius = 12}}})

local Game = process(function(self)
    Ship {x = W / 2, y = H / 2, angle = -90}
    for i = 0, 3 do
        Rock {x = 80 + i * 160, y = i % 2 == 0 and 80 or 400, angle = 35 + i * 90}
    end

    while not key(KEY_ESCAPE) do
        draw_text {text = "Score: " .. score, x = 20, y = 20, size = 20}
        local message = #find(Rock) == 0 and "You win!" or #find(Ship) == 0 and "Game over"
        if message then
            draw_text {text = message, x = W // 2, y = 220, size = 40, align = TEXT_ALIGN_CENTER}
        end
        frame()
    end
    for _, rock in ipairs(find(Rock)) do kill(rock) end
end)

start(function() Game() end, {title = "Vector asteroids", width = W, height = H})
