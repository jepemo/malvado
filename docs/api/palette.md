# Color palettes

A palette stores 1..=256 colors. It is independent of images and FPG assets;
assign colors explicitly when drawing indexed artwork or cycling colors.
See [images](images.md), [FPG import](fpg.md), and [drawing](drawing.md).

[Indexed sprites](images.md#indexed-sprites) retain a live palette. To recolor
several actors together, give them the same handle. To change one actor only,
clone the palette and assign the clone to that actor.

## Lua API (8 operations)

Palette handles support both `palette_get(p, index)` and `p:get(index)` method
forms, with the same arguments after the receiver. Other handle operations
also have methods: `size`, `set`, `colors`, `clone`, `find`, and `rotate`.
Use the functions as `mv.palette_create(...)` or globals after
`import_globals()`.

Palette functions are available as `mv.palette_name(...)`, as
`mv.palette.name(...)`, and as globals after `import_globals()`. Color
constructors used in palettes are available both as `mv.rgb(...)` and
`mv.color.rgb(...)`; all return fresh positional mutable RGBA tables. See the
[color guide](color.md) for channel validation and color conversion details.

| Function | Signature and behavior |
| --- | --- |
| `palette_create` | `palette_create(colors)` copies a dense array of 1..=256 colors. |
| `palette_size` | `palette_size(palette)` returns the number of entries. |
| `palette_get` | `palette_get(palette, index)` reads one entry. Lua indexes are zero-based. |
| `palette_set` | `palette_set(palette, index, color)` replaces an entry. |
| `palette_colors` | `palette_colors(palette)` returns a copied Lua array (whose table slots are 1-based). |
| `palette_clone` | `palette_clone(palette)` makes an independent deep copy. |
| `palette_find` | `palette_find(palette, color)` returns a zero-based nearest RGB index; alpha is ignored. |
| `palette_rotate` | `palette_rotate(palette, {first = integer, last = integer, steps = integer?})` rotates the inclusive, zero-based range; omitted `steps` is 1. |

Lua owns the handle. Garbage collection releases its native reference. A palette
can be shared by Lua references to the same handle; `palette_clone` creates
independent storage. Index and range errors raise Lua errors. One-entry ranges
and zero steps are no-ops. Rotation steps are signed. Search uses squared RGB
distance, ignores alpha, always returns an index, and resolves equal distances
to the lowest index. Invalid options and out-of-range indexes raise errors
before changing the palette.

Process instances share the same palette handle when it comes from their
[defaults](lua-processes.md#default-fields). Use `palette:clone()` when each
instance needs its own mutable palette.

The named colors in `mv.colors` and their global-import forms share the same
read-only native values. Palette values and color operations do not require a
graphics context. A palette may be created and used headlessly. Its Lua handle
releases its native reference when collected; active references remain valid
through normal game shutdown cleanup.

```lua
local p = mv.palette_create({mv.rgb(0, 0, 0), mv.rgb(255, 255, 255)})
p:set(1, mv.rgb(255, 0, 0))
assert(p:find(mv.rgb(255, 0, 0)) == 1)
```

## C API

Include `malvado/palette.h`. `mv_palette_create` copies its input and returns
one owned reference. Use `mv_palette_retain` and `mv_palette_release` to share
and release references; release destroys the object at zero. Calls are
context-free and owner-thread only. `mv_palette_clone` creates independent
storage. Indices are zero-based. `mv_palette_copy` writes only when capacity
is sufficient. Failures preserve outputs and existing contents. Rotation is
inclusive and supports `INT64_MIN`; see the header for exact signatures.

```c
MvPalette *palette = NULL;
MvColor colors[] = {{0, 0, 0, 255}, {255, 255, 255, 255}};
if (mv_palette_create(colors, 2, &palette) != MV_OK) return 1;
/* Use palette, then release exactly the owned reference. */
mv_palette_release(palette);
```

## Rust API

`malvado::Palette::new(&[malvado::graphic::Color])` copies 1..=256 entries. The palette owns
native storage and releases it on drop. It is local to its creating thread and
cannot be sent or shared across threads. `try_clone()` creates independent
storage; `colors()` returns an owned snapshot. Indexes are zero-based.
`find()` returns the nearest RGB entry and ignores alpha. It compares squared
RGB distance and resolves equal distances to the lowest index. `rotate(first,
last, steps)` uses an inclusive range.

```rust
use malvado::{Palette, graphic::Color};
let mut palette = Palette::new(&[Color::rgb(0, 0, 0), Color::rgb(255, 255, 255)])?;
palette.rotate(0, 1, -1)?;
# Ok::<(), malvado::Error>(())
```

Try the interactive [Palette Editor](../../examples/palette-editor/README.md) or
[Palette Cycling](../../examples/palette-cycling/README.md).
