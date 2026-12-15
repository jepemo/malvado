# Process visual properties

Each process has native, copied visual properties: `alpha`, `tint`, and
`blend`. They style the process graph and its retained drawing commands without
changing a shared image, graphic, collision shape, or command color.
For [indexed sprites](images.md#indexed-sprites), the renderer looks up the
palette color before it applies tint, opacity, and blending.

## Lua

Set these fields in process defaults or on a live process handle:

```lua
local mv = require("malvado")
local Actor = mv.process(function(self)
  self.alpha = 0.6
  self.tint = {255, 120, 40, 255}
  self.blend = "add"
  print(self.alpha, self.tint[1], self.blend)
  mv.frame()
end, {defaults = {alpha = 0.8, tint = mv.colors.WHITE, blend = "alpha"}})
```

The defaults are alpha `1`, opaque white tint, and `"alpha"` blending. Accepted
blend strings are `"alpha"`, `"add"`, and `"multiply"`. Alpha must be a finite
number in the inclusive range 0..1. Tint accepts the same RGB(A) forms and
channel validation as drawing colors; omitted alpha is 255. Assignment copies
the channels. Assigning `nil` resets alpha, tint, and blend to their defaults.
Invalid types, values, names, and attempts to write these fields in a dead
handle raise an error without changing the prior value. Reads return the stored
value; tint reads return a fresh mutable RGBA table.

### Migration

Lua `alpha`, `tint`, and `blend` are now reserved native process properties.
Code that used one of those names for unrelated custom data must rename that
field in process defaults, spawn options, and handle accesses. For example,
rename a gameplay field from `alpha` to `effect_alpha`. The `effects` name
is still available for custom data.

The properties are native process fields, not Lua-only overrides. Process
creation copies them before the process becomes visible. A process handle can
read them after spawn; like other live process fields, writes are only valid
while it is alive. They are present in ordinary defaults, instance fields,
and handle accesses. The legacy `frame` shim does not add a competing visual
state model; its historical custom names `fpgIndex` and `fpg` remain legacy
graphic selectors, not names for these properties.

With channels normalized to 0..1, let `S` be source RGB multiplied by tint
RGB, `A` be source alpha × tint alpha × process alpha, and `D` be destination
RGB. The result on an opaque destination is:

| Blend | Output RGB, per channel |
| --- | --- |
| `alpha` | `S*A + D*(1-A)` |
| `add` | `min(1, D + S*A)` |
| `multiply` | `D*((1-A) + S*A)` |

Zero opacity leaves the destination unchanged in all three modes. Opacity
applies to each drawn element: overlapping elements from one process can
blend more than once. There is no gamma or color-space conversion.

For solid vertex colors, the renderer rounds the tinted RGB and combined
alpha to the nearest byte. For textures and glyphs, it rounds the vertex
color or tint factor before multiplying by the sampled RGBA on the GPU.
Multiply uses an internal shader to premultiply the effective RGB by `A`.
All three modes use raylib's default alpha-channel blend factors. Window
framebuffer alpha is not a portable contract for transparent compositing.

The properties affect automatic 2D process graphs (primitive graphics, images,
and animation-selected images) and the process's retained primitive, text, and
image commands. They do not affect persistent game text, the background,
fade overlay, debug overlays, collision, or unrelated processes. Graphs draw
before their process commands. Existing z/creation ordering and visibility
remain in force: running and frozen processes render; sleeping and dead
processes do not. `mv_window_draw_process_commands` explicitly draws a live
process's commands using the caller's current clip and scroll scopes and the
selected process's visual properties. Hosts that draw with raylib directly
must end their own shader and blend scopes before calling either process pass.

Values remain double precision in native process state. Rendering converts
channels to 8-bit RGBA and alpha to an 8-bit factor; geometry and draw ordering
are unchanged. Errors include invalid alpha or blend values, invalid process
references, unavailable context, and an unavailable multiply shader. The last
case skips that process draw and reports a renderer error; it does not change
the stored property. Add and multiply also report a renderer error when the
raylib profile does not support custom blend factors. The pinned raylib 6.2
rlgl implementation supports those factors on OpenGL 3.3 and GLES2/3, but not
its OpenGL 4.3 path. OpenGL 3.3 desktop pixel fixtures verify alpha, tint, all
three blend modes, zero-alpha behavior, transparent image texels, and retained
commands. GLES shader behavior is implemented for Android but is not verified
by those fixtures. Other graphics profiles are unverified.

## C

`MvColor` is four copied `unsigned char` channels. `MvBlend` contains
`MV_BLEND_ALPHA`, `MV_BLEND_ADD`, and `MV_BLEND_MULTIPLY`. Getters return
`MvResult` and write only on success; setters return `MvResult` and leave state
unchanged on invalid input or a dead reference.

```c
double alpha;
MvColor tint;
MvBlend blend;
mv_process_alpha(ctx, process, &alpha);
mv_process_tint(ctx, process, &tint);
mv_process_blend(ctx, process, &blend);
mv_process_set_alpha(ctx, process, 0.6);
mv_process_set_tint(ctx, process, (MvColor){255, 120, 40, 255});
mv_process_set_blend(ctx, process, MV_BLEND_ADD);
```

Use `mv_process_spawn_related_with_visual` with an `MvProcessVisual` when the
initial values must be installed before publication. Invalid alpha or blend
fails without publishing a process or taking ownership of `user`.

## Rust

`Handle` and `ProcessContext` provide `alpha()`, `set_alpha(f64)`, `tint()`,
`set_tint(Color)`, `blend()`, and `set_blend(Blend)`, each returning
`Result<_, Error>`. `Blend` is re-exported from the crate root and prelude.
`SpawnOptions` initializes the values atomically:

```rust
use malvado::{Blend, SpawnOptions, graphic::Color};
# let mut game = malvado::Game::new()?;

let actor = game.spawn_with(SpawnOptions {
    alpha: 0.6,
    tint: Color::rgba(255, 120, 40, 255),
    blend: Blend::Add,
    ..SpawnOptions::default()
}, |process| async move {
    process.set_alpha(0.5)?;
    process.frame().await;
    Ok(())
})?;
# assert_eq!(actor.alpha()?, 0.6);
# game.tick()?;
# assert_eq!(actor.alpha()?, 0.5);
# Ok::<(), Box<dyn std::error::Error>>(())
```

Rust spawn validation rejects non-finite or out-of-range alpha before invoking
the process factory. Native errors preserve the same state and lifetime rules.
Adding these fields to `SpawnOptions` means exhaustive struct literals must now
set `alpha`, `tint`, and `blend`. Use `..SpawnOptions::default()` for values
that should keep their defaults.

This Rust source change does not change the layout of any existing C type.
