-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

local mv = require("malvado")
local ok, message = pcall(mv.load_image, "fixtures/red.png")
assert(not ok and message:match("open window"))
assert(not pcall(mv.load_image, "a\0b.png"))
assert(not pcall(mv.image_size, {}))
local drawn, draw_error = pcall(mv.draw_image, {image = {}, x = 0, y = 0})
assert(not drawn and draw_error:find("MvImage"))
assert(mv.draw_image_region == nil)

mv.import_globals()
local function fails(fragment, fn, ...)
    local ok, error_message = pcall(fn, ...)
    assert(not ok and tostring(error_message):find(fragment, 1, true), tostring(error_message))
end
fails("open window", image_create, 4, 4)
fails("1..8192", image_create, 0, 4)
fails("open window", load_image, "fixtures/red.png", {mutable = true})
fails("open window", load_asset, "fixtures/red.png", {mutable = true})
fails("unknown option", load_image, "fixtures/red.png", {other = true})
fails("only valid for PNG", load_asset, "fixtures/atlas.json", {mutable = true})
fails("only valid for PNG", load_asset, "fixtures/atlas.json", {mutable = false})
fails("boolean", load_asset, "fixtures/red.png", {mutable = "yes"})

-- Every form runs the same function.
local operations = {"create", "clone", "crop", "is_mutable", "get_pixel", "set_pixel", "clear",
    "fill", "get_pixels", "set_pixels", "blit", "encode", "save"}
for _, name in ipairs(operations) do
    local flat = "image_" .. name
    assert(type(mv[flat]) == "function" and mv.image[name] == mv[flat] and _G[flat] == mv[flat], flat)
    assert(not pcall(mv[flat]) and not pcall(mv[flat], {}))
end
assert(mv.image.load == mv.load_image and mv.image.size == mv.image_size)
assert(mv.image.load_indexed == nil)
