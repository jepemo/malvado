-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

require("malvado").import_globals()

local SIZE = 32 -- Canvas width and height in pixels.
local SCALE = 10 -- Screen pixels for each canvas pixel.
local TILE = 8 -- Width and height of the stamp.
local FILE = "pixel-editor.png"
local HELP = "C clear  U undo  X copy  Space stamp  S save"

-- Build all pixels as one RGBA string. This is faster than many set_pixel calls.
local function checkerboard()
    local pixels = {}
    for y = 0, TILE - 1 do
        for x = 0, TILE - 1 do
            local shade = (x + y) % 2 * 255
            pixels[#pixels + 1] = string.char(shade, 255, 255, 255)
        end
    end
    local image = image_create(TILE, TILE)
    image_set_pixels(image, table.concat(pixels))
    return image
end

local Editor = process(function(self)
    local canvas = image_create(SIZE, SIZE, BLACK)
    local stamp = checkerboard()
    local backup = image_clone(canvas)
    local status = HELP
    image_blit(canvas, stamp)

    while not key(KEY_ESCAPE) do
        local mouse_x, mouse_y = mouse_position()
        local x, y = mouse_x // SCALE, mouse_y // SCALE
        local inside = x >= 0 and x < SIZE and y >= 0 and y < SIZE

        if inside and mouse_button(MOUSE_LEFT) then
            image_set_pixel(canvas, x, y, ORANGE)
        end
        if key_pressed(KEY_C) then
            backup = image_clone(canvas)
            image_clear(canvas, BLACK)
        end
        if key_pressed(KEY_U) then
            image_blit(canvas, backup, {blend = "replace"})
        end
        -- A crop region must fit in the image. A blit clips at the edges.
        if inside and x + TILE <= SIZE and y + TILE <= SIZE and key_pressed(KEY_X) then
            stamp = image_crop(canvas, {x = x, y = y, width = TILE, height = TILE})
        end
        if inside and key_pressed(KEY_SPACE) then
            image_blit(canvas, stamp, {x = x, y = y})
        end
        -- Save once for each key press. Never write a file in every frame.
        if key_pressed(KEY_S) then
            local ok, message = pcall(image_save, canvas, FILE)
            status = ok and "Saved " .. FILE or "Could not save the image"
            print(ok and status or message)
        end

        draw_image {image = canvas, x = 0, y = 0, scale = SCALE}
        draw_text {text = status, x = 6, y = SIZE * SCALE + 8, size = 10}
        frame()
    end
end)

start(function() Editor() end, {title = "Pixel editor", width = SIZE * SCALE, height = SIZE * SCALE + 28})
