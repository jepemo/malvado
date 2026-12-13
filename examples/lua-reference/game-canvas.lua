local mv = require("malvado")

local Pointer = mv.process(function(self)
  self.camera = false
  while true do
    local width, height = mv.window_size()
    local x, y = mv.window_to_game(width / 2, height / 2)
    if x then
      mv.draw_circle {x = math.floor(x), y = math.floor(y), radius = 4, color = mv.colors.WHITE}
    end
    x, y = mv.input.mouse_game_position()
    if x then
      mv.draw_circle {x = math.floor(x), y = math.floor(y), radius = 3, color = mv.colors.RED}
    end
    mv.frame()
  end
end)

return {
  width = 640, height = 480,
  game_width = 320, game_height = 180, scale_mode = mv.SCALE_FIT,
  init = function()
    print(mv.game_size())
    mv.clear_screen {30, 45, 70, 255}
    Pointer()
  end,
}
