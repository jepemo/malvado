# Indexed image palettes

This Lua example loads one transparent sprite and draws it three times. The
first two actors share one palette, so changing that palette recolors both
actors. The third actor cycles between three palettes. All three actors play
the same two-frame atlas animation while the colors change.

Run from the repository root:

```sh
./build/malvado run examples/indexed-palettes/main.lua
```

Press Escape to exit. Expect the two left sprites to change together while the
right sprite changes era. The PNG has transparent pixels around the
sprite. The palette uses the exact opaque RGB colors in the source image;
partial alpha and colors missing from the source palette are not accepted.

The PNG is original Malvado art (Apache-2.0). Run
`python3 examples/indexed-palettes/generate_sprite.py` to regenerate it. This
lesson has no C or Rust variant yet; both bindings can use indexed image regions
and animation frames.

See the [image guide](../../docs/api/images.md), [palette guide](../../docs/api/palette.md),
and [dynamic palettes roadmap](../../docs/roadmap/dynamic-palettes.md).
