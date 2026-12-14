-- Malvado 2; SPDX-License-Identifier: Apache-2.0
local mv = require("malvado")
local hue, saturation, value = 210, 0.8, 0.9
local selected = mv.hsv(hue, saturation, value)

local function clamp(v, low, high) return math.max(low, math.min(high, v)) end

local Scene = mv.process(function()
    while not mv.key(mv.KEY_ESCAPE) do
        local previous_hex = mv.color_to_hex(selected)
        if mv.key(mv.KEY_LEFT) then hue = (hue - 1) % 360 end
        if mv.key(mv.KEY_RIGHT) then hue = (hue + 1) % 360 end
        if mv.key(mv.KEY_UP) then saturation = clamp(saturation + 0.01, 0, 1) end
        if mv.key(mv.KEY_DOWN) then saturation = clamp(saturation - 0.01, 0, 1) end
        if mv.key(mv.KEY_A) then value = clamp(value + 0.01, 0, 1) end
        if mv.key(mv.KEY_Z) then value = clamp(value - 0.01, 0, 1) end
        selected = mv.hsv(hue, saturation, value, 220)
        local hex = mv.color_to_hex(selected)
        if hex ~= previous_hex and (mv.key_pressed(mv.KEY_LEFT) or mv.key_pressed(mv.KEY_RIGHT)) then
            print("Hue changed the swatch: " .. hex)
        end
        local roundtrip = mv.color_from_hex(hex)
        local hsl_h, hsl_s, hsl_l = mv.color_to_hsl(selected)
        local hsl_color = mv.hsl(hsl_h, hsl_s, hsl_l, 220)
        local gray = mv.color_grayscale(selected)
        mv.clear_screen(mv.colors.DARK_GRAY)
        mv.draw_rect {x=20, y=18, width=90, height=52, color=roundtrip}
        mv.draw_rect {x=20, y=80, width=90, height=24, color=mv.color_lerp(selected, mv.colors.WHITE, 0.5)}
        mv.draw_rect {x=20, y=112, width=90, height=24, color=mv.color_lighten(selected, 0.25)}
        mv.draw_rect {x=20, y=144, width=90, height=24, color=mv.color_darken(selected, 0.25)}
        mv.draw_rect {x=20, y=176, width=90, height=24, color=gray}
        mv.draw_rect {x=20, y=208, width=90, height=24, color=hsl_color}
        mv.draw_text {x=125, y=20, text=string.format("HSV %.0f deg, S %.2f V %.2f", hue, saturation, value), size=14}
        mv.draw_text {x=125, y=44, text=string.format("HSL %.0f deg, S %.2f L %.2f", hsl_h, hsl_s, hsl_l), size=14}
        mv.draw_text {x=125, y=68, text="Hex roundtrip: " .. hex, size=14}
        mv.draw_text {x=125, y=92, text="White lerp (50%)", size=14}
        mv.draw_text {x=125, y=124, text="Lighten (25%)", size=14}
        mv.draw_text {x=125, y=156, text="Darken (25%)", size=14}
        mv.draw_text {x=125, y=184, text="Grayscale", size=14}
        mv.draw_text {x=125, y=212, text="HSL roundtrip; alpha = 220/255", size=14}
        mv.draw_text {x=20, y=240, text="Left/right hue; up/down saturation; A/Z value; Escape exits", size=12}
        mv.frame()
    end
end)

return {title="Color Playground", width=420, height=270, init=function() Scene() end}
