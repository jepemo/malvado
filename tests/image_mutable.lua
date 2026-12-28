-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
mv.import_globals()

local function fails(fragment, fn, ...)
    local ok, message = pcall(fn, ...)
    assert(not ok and tostring(message):find(fragment, 1, true), tostring(message))
end

local function same(color, r, g, b, a)
    assert(color[1] == r and color[2] == g and color[3] == b and color[4] == a,
        table.concat(color, ","))
end

local function check_creation()
    local image = image_create(4, 3)
    assert(image_is_mutable(image))
    local width, height = image:size()
    assert(width == 4 and height == 3)
    assert(image_get_pixels(image) == string.rep("\0", 48))
    same(image_get_pixel(image_create(1, 1, {r = 1, g = 2, b = 3, a = 4}), 0, 0), 1, 2, 3, 4)
    for _, size in ipairs({0, -1, 8193, math.maxinteger}) do
        fails("1..8192", image_create, size, 1)
        fails("1..8192", image_create, 1, size)
    end
    fails("integer", image_create, 1.5, 1)
    fails("integer", image_create, "1", 1)
    fails("color", image_create, 1, 1, 7)
    fails("image_create(", image_create, 1)
end

local function check_pixels()
    local image = mv.image.create(4, 3, BLACK)
    image:set_pixel(3, 2, {10, 20, 30, 40})
    same(image:get_pixel(3, 2), 10, 20, 30, 40)
    local color = image:get_pixel(3, 2)
    color[1] = 99
    same(image:get_pixel(3, 2), 10, 20, 30, 40)
    for _, position in ipairs({{-1, 0}, {4, 0}, {0, 3}, {0, 2^40 | 0}}) do
        fails("must be in", image_get_pixel, image, position[1], position[2])
        fails("must be in", image_set_pixel, image, position[1], position[2], RED)
    end
    fails("integer", image_get_pixel, image, 0.5, 0)
    fails("color", image_set_pixel, image, 0, 0, {1, 2})
    image:fill(RED, {x = 1, y = 0, width = 2, height = 2})
    same(image:get_pixel(2, 1), 255, 0, 0, 255)
    same(image:get_pixel(0, 0), 0, 0, 0, 255)
    local bad = {
        {x = 0, y = 0, width = 0, height = 1}, {x = 3, y = 0, width = 2, height = 1},
        {x = -1, y = 0, width = 1, height = 1}, {x = 0, y = 0, width = 1, height = 4},
    }
    for _, region in ipairs(bad) do
        fails("region", image_fill, image, RED, region)
        fails("region", image_crop, image, region)
        fails("region", image_get_pixels, image, region)
        fails("region", image_set_pixels, image, "", region)
        fails("region", image_blit, image, image, {source = region})
    end
    fails("integer", image_crop, image, {x = 0, y = 0, width = 1})
    fails("unknown option", image_crop, image, {x = 0, y = 0, width = 1, height = 1, w = 1})
    fails("table", image_fill, image, RED, nil)
    fails("table", image_crop, image, nil)

    local bytes = "\0\1\2\3\255\0\0\0"
    local region = {x = 1, y = 2, width = 2, height = 1}
    image:set_pixels(bytes, region)
    assert(image:get_pixels(region) == bytes and #image:get_pixels() == 48)
    fails("exactly 8 bytes, got 7", image_set_pixels, image, bytes:sub(2), region)
    fails("exactly 48 bytes", image_set_pixels, image, bytes)
    fails("string", image_set_pixels, image, 12345678, region)
    assert(image:get_pixels(region) == bytes)
    image:clear()
    assert(image:get_pixels() == string.rep("\0", 48))
    image:clear(GREEN)
    same(image:get_pixel(0, 0), 0, 255, 0, 255)
end

local function check_copies()
    local source = image_create(2, 2, BLUE)
    local alias, copy = source, source:clone()
    local crop = source:crop({x = 1, y = 1, width = 1, height = 1})
    source:clear(RED)
    same(alias:get_pixel(0, 0), 255, 0, 0, 255)
    same(copy:get_pixel(0, 0), 0, 0, 255, 255)
    same(crop:get_pixel(0, 0), 0, 0, 255, 255)
    assert(crop:size() == 1)

    local canvas = image_create(3, 1, GREEN)
    canvas:blit(image_create(1, 1, {255, 0, 0, 128}), {x = 1})
    same(canvas:get_pixel(1, 0), 128, 127, 0, 255)
    canvas:blit(image_create(1, 1), {x = 2, blend = "replace"})
    same(canvas:get_pixel(2, 0), 0, 0, 0, 0)
    canvas:blit(source, {x = 50, y = -50})
    canvas:blit(source, {x = -1, source = {x = 0, y = 0, width = 2, height = 1}, blend = "alpha"})
    same(canvas:get_pixel(0, 0), 255, 0, 0, 255)
    same(canvas:get_pixel(1, 0), 128, 127, 0, 255)
    fails("blend", image_blit, canvas, source, {blend = "add"})
    fails("blend", image_blit, canvas, source, {blend = "alpha\0"})
    fails("unknown option", image_blit, canvas, source, {scale = 2})
    fails("integer", image_blit, canvas, source, {x = 0.5})
    fails("integer range", image_blit, canvas, source, {x = 2^40 | 0})
    fails("malvado.image", image_blit, canvas, {})
end

local function check_loading()
    local cached, again = load_image("fixtures/red.png"), load_image("fixtures/red.png", {})
    assert(not cached:is_mutable() and not again:is_mutable())
    assert(not load_image("fixtures/red.png", {mutable = false}):is_mutable())
    local first = load_image("fixtures/red.png", {mutable = true})
    local second = mv.image.load("fixtures/red.png", {mutable = true})
    assert(first:is_mutable() and second:is_mutable())
    same(first:get_pixel(0, 0), 255, 0, 0, 255)
    first:clear(BLUE)
    same(second:get_pixel(0, 0), 255, 0, 0, 255)
    same(cached:clone():get_pixel(0, 0), 255, 0, 0, 255)
    fails("not mutable", image_get_pixel, cached, 0, 0)
    fails("not mutable", image_set_pixel, cached, 0, 0, RED)
    fails("not mutable", image_get_pixels, cached)
    fails("not mutable", image_blit, cached, first)
    fails("unknown option", load_image, "fixtures/red.png", {editable = true})
    fails("boolean", load_image, "fixtures/red.png", {mutable = 1})
    fails("table", load_image, "fixtures/red.png", true)
    fails("load_image(", load_image, "fixtures/red.png", {}, 1)
    fails("missing.png", load_image, "fixtures/missing.png", {mutable = true})
    fails("could not load PNG", load_image, "image_mutable.lua", {mutable = true})
    local asset = load_asset("fixtures/red.png", {mutable = true, pivot = "center"})
    asset:clear(GREEN)
    same(cached:clone():get_pixel(0, 0), 255, 0, 0, 255)
    assert(not load_asset("fixtures/red.png"):is_mutable())

    -- Indexed images are read-only sources. Copies use the current colors.
    local palette = palette_create({RED, GREEN, BLUE})
    local indexed = load_indexed_image("fixtures/red.png", palette)
    assert(not indexed:is_mutable())
    fails("not mutable", image_clear, indexed)
    palette:set(0, WHITE)
    same(indexed:clone():get_pixel(0, 0), 255, 255, 255, 255)
end

local function check_output()
    local image = image_create(2, 1, {1, 2, 3, 0})
    image:set_pixel(1, 0, {200, 100, 50, 128})
    local bytes = image_encode(image, "png")
    assert(bytes:sub(1, 8) == "\137PNG\r\n\26\n" and bytes == image:encode("png"))
    fails("image_encode(", image_encode, image)
    fails("'png'", image_encode, image, "PNG")
    fails("'png'", image_encode, image, "png\0")

    local path = assert(os.getenv("MALVADO_IMAGE_TEST_PNG"))
    assert(image_save(image, path) == true and image:save(path) == true)
    local file = assert(io.open(path, "rb"))
    assert(file:read("a") == bytes)
    file:close()
    local loaded = load_image(path, {mutable = true})
    assert(loaded:get_pixels() == image:get_pixels())
    assert(os.remove(path))
    fails("zero byte", image_save, image, path .. "\0.png")
    fails("empty", image_save, image, "")
    fails("must end in .png", image_save, image, path .. ".jpg")
    fails("folder does not exist", image_save, image, path .. "-missing/a.png")
    fails("string", image_save, image, 7)

    storage_write("drawing.png", image_encode(image, "png"))
    assert(storage_read("drawing.png") == bytes)
    storage_delete("drawing.png")
end

-- The test host reads these screen positions in every frame. All three must
-- show the same color, first red and later green.
local worker = process(function(self)
    check_creation()
    check_pixels()
    check_copies()
    check_loading()
    check_output()
    local image = image_create(8, 8, RED)
    local drawing = process(function(actor)
        while true do
            draw_image({image = image, x = actor.x, y = 0})
            frame()
        end
    end)
    local commands, frozen = drawing({x = 16}), drawing({x = 32})
    self.graph = image
    -- The new processes must draw once before one of them freezes.
    frame()
    frame()
    signal(frozen, SIGNAL_FREEZE)
    for _ = 1, 5 do frame() end
    image:clear(BLUE)
    image:clear(GREEN)
    collectgarbage()
    for _ = 1, 5 do frame() end
    kill(commands)
    kill(frozen)
end)

start(function() worker() end, {width = 64, height = 64, title = "Mutable Lua images", app_id = "test.image.mutable"})
