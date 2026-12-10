-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local sprite
local width, height = 320, 180

local particle = mv.process(function(self)
    local age = 0
    while age < self.life do
        age = age + self.delta
        self.x = self.x + self.vx * self.delta
        self.y = self.y + self.vy * self.delta
        self.alpha = math.max(0, 1 - age / self.life)
        mv.draw_image {image = sprite, x = self.x, y = self.y}
        mv.frame()
    end
end)

local emitter = mv.process(function(self)
    while true do
        self.phase = self.phase + self.delta
        if self.phase >= 0.2 then
            self.phase = self.phase - 0.2
            self.index = self.index + 1
            local angle = self.index * 2.399
            particle({x = width / 2, y = height / 2, vx = math.cos(angle) * 55,
                vy = math.sin(angle) * 55, life = 1.4})
        end
        mv.frame()
    end
end)

return {
    title = "Process particles",
    width = width,
    height = height,
    init = function()
        sprite = mv.load_image("../features/image/assets/tile.png")
        emitter({phase = 0, index = 0})
    end,
}
