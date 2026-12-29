-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local task = mv.process(function()
  local audio
  local guard <close> = setmetatable({}, {__close = function()
    if audio then audio.finish() end
    local file = assert(io.open("closed.txt", "ab"))
    assert(file:write("1"))
    assert(file:close())
  end})
  local file = assert(io.open("message.bin", "rb"))
  assert(file:read("a") == string.char(0, 13, 10, 255))
  assert(file:close())
  local temporary = os.tmpname()
  assert(os.remove(temporary))
  local atlas = mv.load_asset("atlas.json")
  assert(mv.atlas_sprite_id(atlas, "red") == 7)
  -- The clone reads the pixels of a read-only image back from the GPU.
  local picture = mv.image_clone(mv.load_image("red.png"))
  local red = mv.image_get_pixel(picture, 0, 0)
  assert(red[1] == 255 and red[2] == 0 and red[3] == 0 and red[4] == 255)
  mv.image_set_pixel(picture, 0, 0, mv.colors.GREEN)
  local width, height = mv.image_size(picture)
  local bytes = mv.image_get_pixels(mv.image_clone(picture))
  assert(#bytes == width * height * 4 and bytes:sub(1, 4) == "\0\255\0\255")
  assert(mv.image_encode(picture, "png"):sub(2, 4) == "PNG")
  if os.getenv("MALVADO_APK_AUDIO") then audio = require("audio")() end
  local keyboard
  if os.getenv("MALVADO_APK_KEYBOARD") then keyboard = require("keyboard")() end
  local first_x, maximum_x, released, moved
  local text_mode = os.getenv("MALVADO_APK_TEXT")
  local text = ""
  local remaining = 60
  while os.getenv("MALVADO_APK_LIFECYCLE") or remaining > 0 do
    remaining = remaining - 1
    if os.getenv("MALVADO_APK_TOUCH") then
      if released then assert(not mv.mouse_button(mv.MOUSE_LEFT)) end
      if mv.mouse_button(mv.MOUSE_LEFT) then
        local x, y = mv.mouse_position()
        assert(not mv.mouse_button(mv.MOUSE_MIDDLE) and not mv.mouse_button(mv.MOUSE_RIGHT))
        if not first_x then
          assert(mv.mouse_pressed(mv.MOUSE_LEFT) and mv.input.mouse_pressed(mv.MOUSE_LEFT))
          assert(math.abs(x - 160) <= 16 and math.abs(y - 120) <= 16)
          first_x, maximum_x = x, x
          local file = assert(io.open("touch-held.txt", "wb"))
          assert(file:write("1"))
          assert(file:close())
        end
        maximum_x = math.max(maximum_x, x)
        if maximum_x > first_x + 4 and not moved then
          local file = assert(io.open("touch-moved.txt", "wb"))
          assert(file:write("1"))
          assert(file:close())
          moved = true
        end
      elseif first_x and not released then
        assert(mv.mouse_released(mv.MOUSE_LEFT) and mv.input.mouse_released(mv.MOUSE_LEFT))
        assert(maximum_x > first_x + 4)
        local file = assert(io.open("touch.txt", "wb"))
        assert(file:write("1"))
        assert(file:close())
        released = true
      end
    end
    if text_mode then
      while true do
        local character = mv.text_input_next()
        if not character then break end
        text = text .. character
        assert(text == ("aZ0"):sub(1, #text))
        if text == "aZ0" then
          local marker = assert(io.open("text-input.txt", "wb"))
          assert(marker:write(text))
          assert(marker:close())
        end
      end
    end
    if audio then audio.frame() end
    if keyboard then keyboard() end
    mv.set_color {255, 0, 0, 255}
    mv.draw_rect {x = 80, y = 60, width = 160, height = 120}
    -- Vector shapes, outside the red box.
    local crossing = {{x = 10, y = 10}, {x = 60, y = 50}, {x = 60, y = 10}, {x = 10, y = 50}}
    assert(not pcall(mv.draw_polygon, {points = crossing}))
    mv.draw.polyline {points = crossing, thickness = 6, color = {255, 255, 255, 128}}
    mv.draw.bezier {points = crossing, thickness = 3}
    mv.draw.polygon {points = {{x = 10, y = 70}, {x = 60, y = 70}, {x = 35, y = 90}}, filled = false}
    mv.draw.triangle {x1 = 10, y1 = 100, x2 = 60, y2 = 100, x3 = 35, y3 = 120}
    mv.draw.ellipse {x = 35, y = 140, radius_x = 25, radius_y = 10, angle = 20}
    mv.draw.arc {x = 35, y = 180, radius = 20, start_angle = 0, sweep_angle = 270, thickness = 4}
    mv.draw.sector {x = 35, y = 180, radius = 10, start_angle = 0, sweep_angle = -90}
    mv.draw.rect {x = 10, y = 205, width = 50, height = 20, radius = 6, filled = false, thickness = 3}
    mv.draw.point {x = 35, y = 215}
    mv.frame()
  end
  if os.getenv("MALVADO_APK_FAIL") then error("APK_EXPECTED_PROCESS_FAILURE") end
end)
return function() task() end
