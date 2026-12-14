# Colors

Colors use byte channels `(r, g, b, a)` in the range 0..255. Alpha defaults
to 255 when constructing Lua table colors. Color values can be passed to drawing
operations, process tint, and image operations; see [drawing](drawing.md),
[images](images.md), and [FPG import](fpg.md). Color calculations do not need a
graphics context.

## Lua API (13 operations)

All functions are available as `mv.name(...)` and, after `import_globals()`, as
globals. Constructors are also available as `mv.color.rgb(...)` and
`mv.color.rgba(...)`, with the corresponding `mv.color.hsv(...)`, `hsl(...)`,
`from_hex(...)`, conversion and adjustment namespace operations. Color
operations do not have methods: colors are values, not handles. Constructors
and calculations return fresh, positional, mutable RGBA tables.
RGB channels and alpha must be integers in 0..255. HSV/HSL hue is in degrees
and wraps to `[0,360)`; saturation/value/lightness are in `[0,1]`. Output
channels use nearest-byte rounding, ties upward.

Hue uses encoded RGB and the standard HSV/HSL formulas. A color with no chroma
converts to hue 0 and saturation 0. Grayscale uses encoded Rec. 709 weights:
`0.2126 * r + 0.7152 * g + 0.0722 * b`, rounded to the nearest byte, ties up.

| Function | Signature and behavior |
| --- | --- |
| `rgb` | `rgb(r, g, b)` creates an opaque color. |
| `rgba` | `rgba(r, g, b, a)` creates a color with explicit alpha. |
| `hsv` | `hsv(hue, saturation, value[, alpha])`; alpha defaults to 255. |
| `hsl` | `hsl(hue, saturation, lightness[, alpha])`; alpha defaults to 255. |
| `color_from_hex` | `color_from_hex(text)` accepts exactly `#RRGGBB` or `#RRGGBBAA`, ASCII only. |
| `color_to_hex` | `color_to_hex(color)` returns uppercase hex; alpha is omitted when 255. |
| `color_to_hsv` | `color_to_hsv(color)` returns `hue, saturation, value, alpha`. |
| `color_to_hsl` | `color_to_hsl(color)` returns `hue, saturation, lightness, alpha`. |
| `color_lerp` | `color_lerp(from, to, amount)` interpolates RGBA channels. Amount must be finite and in `[0,1]`. |
| `color_lighten` | `color_lighten(color, amount)` moves RGB toward white; preserves alpha. |
| `color_darken` | `color_darken(color, amount)` moves RGB toward black; preserves alpha. |
| `color_grayscale` | `color_grayscale(color)` returns the RGB grayscale value and preserves alpha. |
| `color_with_alpha` | `color_with_alpha(color, alpha)` replaces alpha with an integer in 0..255. |

Hex parsing rejects malformed text. Invalid types, arity, ranges, and non-finite
numbers raise Lua errors. Table colors accept positional RGB(A) entries or
named `r`, `g`, `b`, optional `a` fields. Named color constants are in
`mv.colors`.

```lua
local orange = mv.hsv(30, 1, 1)
local pale = mv.color_lerp(orange, mv.colors.WHITE, 0.4)
local text = mv.color_to_hex(pale)
```

## C API

Include `malvado/color.h`. Functions return `MvResult`; constructors and
conversions preserve output parameters on error. Output pointers must be
non-null; conversion output pointers must be distinct. `mv_color_rgb` and
`mv_color_rgba` reject channels above 255. `mv_color_from_hex` takes pointer
and length (no embedded NUL), and `mv_color_to_hex` needs capacity for the
entire result and NUL. See the header for exact signatures and error behavior.

```c
MvColor color;
if (mv_color_hsl(210.0, 0.7, 0.5, 255, &color) != MV_OK) return 1;
```

## Rust API

`malvado::graphic::Color` provides color constructors and conversion/adjustment methods;
`malvado::Palette` accepts `Color` values. Rust values are independent of
graphics resources and may be used in headless code. See the
[Rust drawing reference](rust-drawing.md) for passing colors to drawing.

```rust
use malvado::graphic::Color;
use malvado::Palette;

fn color_example() -> Result<(), malvado::Error> {
    let orange = Color::hsv(30.0, 1.0, 1.0)?;
    let pale = orange.lighten(0.4)?;
    let palette = Palette::new(&[orange, pale])?;
    assert_eq!(palette.find(orange)?, 0);
    Ok(())
}
```

Try the interactive [Color Playground](../../examples/color-playground/README.md).
