# Color Playground

Adjust HSV color values and compare conversion and adjustment results. Hue is
shown in degrees; saturation, value, and HSL components are shown normalized
from 0 to 1. The displayed hexadecimal value is parsed back into a color for
the large swatch. Additional swatches show RGBA interpolation, lighten, darken,
and grayscale results.

Run from the repository root after building the CLI:

```sh
./build/malvado run examples/color-playground/main.lua
```

Controls: Left/Right changes hue by one degree; Up/Down changes saturation by
0.01; A/Z changes value by 0.01; Escape exits. The window shows
the selected color, its hex roundtrip, and four derived swatches. It needs a
display or virtual display and no assets. It is a standalone Lua lesson, not an
aligned C/Lua/Rust catalog entry. The C and Rust color API snippets in
[the color reference](../../docs/api/color.md) show corresponding constructors
and conversions.
