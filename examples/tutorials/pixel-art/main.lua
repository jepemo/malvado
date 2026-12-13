local mv = require("malvado")
mv.import_globals()

local Player = process(function(self)
  self.graph = rect {width = 12, height = 12, color = {255, 220, 100, 255}}
  camera_follow(self)
  while true do
    if key(KEY_LEFT) then self.x = self.x - 1 end
    if key(KEY_RIGHT) then self.x = self.x + 1 end
    if key(KEY_UP) then self.y = self.y - 1 end
    if key(KEY_DOWN) then self.y = self.y + 1 end
    frame()
  end
end)

local Scene = process(function()
  while true do
    for index = 0, 7 do
      draw_rect {
        x = 20 + index * 24,
        y = 110,
        width = 18,
        height = 24,
        color = {40 + index * 24, 90 + index * 12, 150, 255},
      }
    end
    frame()
  end
end)

local UI = process(function(self)
  self.camera = false
  while true do
    if key_pressed(KEY_1) then set_window_mode(WINDOW_MODE_WINDOWED) end
    if key_pressed(KEY_2) then set_window_mode(WINDOW_MODE_BORDERLESS) end
    if key_pressed(KEY_3) then set_window_mode(WINDOW_MODE_FULLSCREEN) end

    local pointer_x, pointer_y = mouse_game_position()
    if pointer_x then
      draw_circle {
        x = math.floor(pointer_x),
        y = math.floor(pointer_y),
        radius = 3,
        filled = true,
        color = {255, 90, 90, 255},
      }
    end

    local width, height = game_size()
    draw_text {text = "Pixel canvas  |  1/2/3: window modes", x = 8, y = 8, size = 12, color = WHITE}
    draw_text {text = string.format("Canvas: %d x %d", width, height), x = 8, y = 24, size = 10, color = WHITE}
    frame()
  end
end)

start(function()
  Scene({z = 0})
  Player({x = 100, y = 90, z = 1})
  UI({z = 2})
end)
