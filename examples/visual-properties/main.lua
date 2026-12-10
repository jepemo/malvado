-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local sprite

local actor = mv.process(function(self)
    while true do
        mv.draw_image {image = sprite, x = self.x, y = self.y}
        mv.frame()
    end
end)

local pause = mv.process(function(self)
    mv.frame() -- Let both actors publish their first draw command.
    mv.signal(self.actor, "freeze")
    self.actor.alpha = 0.25 -- Live properties remain writable while frozen.
    while true do
        mv.frame()
    end
end)

return {
    title = "Process visual properties",
    width = 320,
    height = 180,
    init = function()
        sprite = mv.load_image("../features/image/assets/tile.png")
        actor({x = 55, y = 90, name = "default"})
        local styled = actor({x = 160, y = 90, name = "add", alpha = 0.65,
            tint = {255, 180, 120}, blend = "add"})
        actor({x = 265, y = 90, name = "multiply", blend = "multiply"})
        pause({actor = styled})
    end,
}
