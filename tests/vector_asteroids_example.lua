-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0
-- Play the real Lua vector asteroids with scripted keys. See vector_asteroids_example.c.

local mv = require("malvado")
local score, polygons = nil, 0
local draw_text, draw_polygon = mv.draw_text, mv.draw_polygon

-- The Lua game creates the ship in its first tick, so the ship starts one tick later than in C.
local function game_tick() return mv.time.ticks() - 1 end

mv.key_pressed = function(name)
    assert(name == mv.KEY_SPACE)
    return game_tick() % 10 == 0
end
mv.key = function(name)
    local tick = game_tick()
    if name == mv.KEY_ESCAPE then
        if tick < 400 then return false end
        assert(score == "Score: 7" and polygons > 1000, score)
        return true
    end
    return tick < 200 and name ~= (tick // 20 % 2 == 1 and mv.KEY_LEFT or mv.KEY_RIGHT)
end
mv.draw_text = function(options)
    score = options.text:match("^Score.*") or score
    return draw_text(options)
end
mv.draw_polygon = function(options)
    polygons = polygons + 1
    return draw_polygon(options)
end

return dofile(assert(os.getenv("MALVADO_VECTOR_ASTEROIDS_SOURCE")))
