-- Malvado 2; project created by Jeremías Pérez and contributors.
-- SPDX-License-Identifier: Apache-2.0

---@meta

---@alias MvColorRGB [integer, integer, integer]
---@alias MvColorRGBA [integer, integer, integer, integer]

---@class MvNamedColor
---@field r integer Red from 0 to 255.
---@field g integer Green from 0 to 255.
---@field b integer Blue from 0 to 255.
---@field a? integer Alpha from 0 to 255. Defaults to 255.

---Read-only native palette value. Both sets of fields expose the same channels.
---@class MvPaletteColor: userdata
---@field r integer Red.
---@field g integer Green.
---@field b integer Blue.
---@field a integer Alpha.
---@field [1] integer Red.
---@field [2] integer Green.
---@field [3] integer Blue.
---@field [4] integer Alpha.

---A palette color or an RGB or RGBA table. Channels are integers from 0 to 255.
---Alpha defaults to 255. Use either positional channels or named fields.
---@alias MvColor MvColorRGB|MvColorRGBA|MvNamedColor|MvPaletteColor

---@class MvPaletteRotateOptions
---@field first integer Inclusive, zero-based first index.
---@field last integer Inclusive, zero-based last index.
---@field steps? integer Signed rotation; defaults to 1.

---@class MvPalette
---@field size fun(self: MvPalette):integer
---@field get fun(self: MvPalette, index: integer):MvPaletteColor Zero-based index.
---@field set fun(self: MvPalette, index: integer, color: MvColor)
---@field colors fun(self: MvPalette):MvPaletteColor[] Copied array; Lua array slots are one-based.
---@field clone fun(self: MvPalette):MvPalette Independent deep copy.
---@field find fun(self: MvPalette, color: MvColor):integer Zero-based nearest RGB index; alpha ignored; ties choose the lowest index.
---@field rotate fun(self: MvPalette, options: MvPaletteRotateOptions) Inclusive zero-based range.

---@class MvColorNamespace
---@field rgb fun(r: integer, g: integer, b: integer): MvColorRGBA
---@field rgba fun(r: integer, g: integer, b: integer, a: integer): MvColorRGBA
---@field hsv fun(hue: number, saturation: number, value: number, alpha?: integer): MvColorRGBA
---@field hsl fun(hue: number, saturation: number, lightness: number, alpha?: integer): MvColorRGBA
---@field from_hex fun(text: string): MvColorRGBA
---@field to_hex fun(color: MvColor): string
---@field to_hsv fun(color: MvColor): number, number, number, integer
---@field to_hsl fun(color: MvColor): number, number, number, integer
---@field lerp fun(from: MvColor, to: MvColor, amount: number): MvColorRGBA
---@field lighten fun(color: MvColor, amount: number): MvColorRGBA
---@field darken fun(color: MvColor, amount: number): MvColorRGBA
---@field grayscale fun(color: MvColor): MvColorRGBA
---@field with_alpha fun(color: MvColor, alpha: integer): MvColorRGBA

---@class MvPaletteNamespace
---@field create fun(colors: MvColor[]): MvPalette
---@field size fun(palette: MvPalette): integer
---@field get fun(palette: MvPalette, index: integer): MvPaletteColor
---@field set fun(palette: MvPalette, index: integer, color: MvColor)
---@field colors fun(palette: MvPalette): MvPaletteColor[]
---@field clone fun(palette: MvPalette): MvPalette
---@field find fun(palette: MvPalette, color: MvColor): integer
---@field rotate fun(palette: MvPalette, options: MvPaletteRotateOptions)

---@param r integer
---@param g integer
---@param b integer
---@return MvColorRGBA
function rgb(r, g, b) end
---@param r integer
---@param g integer
---@param b integer
---@param a integer
---@return MvColorRGBA
function rgba(r, g, b, a) end
---@param hue number Degrees, wraps to [0,360).
---@param saturation number 0..1.
---@param value number 0..1.
---@param alpha? integer 0..255; defaults to 255.
---@return MvColorRGBA
function hsv(hue, saturation, value, alpha) end
---@param hue number Degrees, wraps to [0,360).
---@param saturation number 0..1.
---@param lightness number 0..1.
---@param alpha? integer 0..255; defaults to 255.
---@return MvColorRGBA
function hsl(hue, saturation, lightness, alpha) end
---@param text string #RRGGBB or #RRGGBBAA.
---@return MvColorRGBA
function color_from_hex(text) end
---@param color MvColor
---@return string
function color_to_hex(color) end
---@param color MvColor
---@return number hue
---@return number saturation
---@return number value
---@return integer alpha
function color_to_hsv(color) end
---@param color MvColor
---@return number hue
---@return number saturation
---@return number lightness
---@return integer alpha
function color_to_hsl(color) end
---@param from MvColor
---@param to MvColor
---@param amount number 0..1.
---@return MvColorRGBA
function color_lerp(from, to, amount) end
---@param color MvColor
---@param amount number 0..1.
---@return MvColorRGBA
function color_lighten(color, amount) end
---@param color MvColor
---@param amount number 0..1.
---@return MvColorRGBA
function color_darken(color, amount) end
---@param color MvColor
---@return MvColorRGBA
function color_grayscale(color) end
---@param color MvColor
---@param alpha integer 0..255.
---@return MvColorRGBA
function color_with_alpha(color, alpha) end
---@param colors MvColor[] Dense array of 1..256 colors.
---@return MvPalette
function palette_create(colors) end
---@param palette MvPalette
---@return integer
function palette_size(palette) end
---@param palette MvPalette
---@param index integer Zero-based.
---@return MvPaletteColor
function palette_get(palette, index) end
---@param palette MvPalette
---@param index integer Zero-based.
---@param color MvColor
function palette_set(palette, index, color) end
---@param palette MvPalette
---@return MvPaletteColor[] Copy; table slots are one-based.
function palette_colors(palette) end
---@param palette MvPalette
---@return MvPalette
function palette_clone(palette) end
---@param palette MvPalette
---@param color MvColor
---@return integer Zero-based nearest RGB match.
function palette_find(palette, color) end
---@param palette MvPalette
---@param options MvPaletteRotateOptions Inclusive range and optional signed rotation.
function palette_rotate(palette, options) end

---@class MvColorPalette
---@field BLACK MvPaletteColor RGBA (0, 0, 0, 255).
---@field WHITE MvPaletteColor RGBA (255, 255, 255, 255).
---@field TRANSPARENT MvPaletteColor RGBA (0, 0, 0, 0).
---@field GRAY MvPaletteColor RGBA (128, 128, 128, 255).
---@field LIGHT_GRAY MvPaletteColor RGBA (211, 211, 211, 255).
---@field DARK_GRAY MvPaletteColor RGBA (64, 64, 64, 255).
---@field RED MvPaletteColor RGBA (255, 0, 0, 255).
---@field GREEN MvPaletteColor RGBA (0, 255, 0, 255).
---@field BLUE MvPaletteColor RGBA (0, 0, 255, 255).
---@field YELLOW MvPaletteColor RGBA (255, 255, 0, 255).
---@field CYAN MvPaletteColor RGBA (0, 255, 255, 255).
---@field MAGENTA MvPaletteColor RGBA (255, 0, 255, 255).
---@field ORANGE MvPaletteColor RGBA (255, 165, 0, 255).
---@field PURPLE MvPaletteColor RGBA (128, 0, 128, 255).
---@field PINK MvPaletteColor RGBA (255, 192, 203, 255).
---@field BROWN MvPaletteColor RGBA (165, 42, 42, 255).
