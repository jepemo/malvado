# Draw a PNG image

Automatic process images use the process's native
[alpha, tint, and blend properties](process-visual-properties.md).

You can load a PNG image after you open a window. By default, drawing uses the full image at its original size and places its top-left corner at the given position.

## Indexed sprites

Use the [indexed palette example](../../examples/indexed-palettes/README.md) to
see three animated sprites share one transparent PNG. Export an ordinary PNG
from your art tool and list its opaque RGB colors in a source palette. The
loader maps exact RGB values to palette positions. It rejects duplicate source
RGB values, unmapped opaque pixels, and partially transparent source pixels.
Fully transparent pixels stay invisible. Index zero is a normal color.

- **Lua:** `mv.load_indexed_image(path, source_palette)` resolves the game asset
  path. Use the resulting image as `self.graph`, or pass it to `mv.parse_atlas`
  or `mv.parse_aseprite` and select a sprite or an animation. Assign
  `self.palette = alternate` after the graph, or pass `graph` and `palette` in
  the same spawn table. `self.palette = nil` restores the live source palette.
  Lua palette handles compare equal when they refer to the same palette.
- **C:** `mv_image_from_indexed_png(bytes, length, source, &image, diagnostic,
  capacity)` returns an owned image on success. Use existing image region and
  animation bindings. Set the override with
  `mv_process_image_palette_set(ctx, process, palette)` (`NULL` resets it).
  `mv_process_image_palette_get(ctx, process, &palette)` borrows the override.
- **Rust:** use `Image::from_indexed_png(window, bytes, &source)` or, with the
  `assets` feature, `game.load_indexed_image(window, path, &source)`. With both
  `graphics` and `assets`, use
  `handle.set_image_palette(Some(&alternate))` or `None` to reset. The getter
  `handle.image_palette()` returns an owned palette handle when set.
  The Rust loader returns a typed error code without pixel-level diagnostics.

The override must match the source palette length for every frame. Failed
assignments leave the current override in place. Reset is also valid when a
live process has no indexed graph. Frame progression, sleep and
freeze keep it; replacing the graph or animation binding clears it. Retained
image and sprite draw commands use the live source palette, not the process
override. Drawing looks up palette RGBA, then applies process tint and opacity,
then blends. Recoloring does not change pivots, geometry or colliders.

A graphics window is required. Indexed textures use nearest-neighbor sampling.
PNG input is limited to 64 MiB and 8192 pixels per side. Indexed images are
limited to 4 Mi pixels before decoding. Each source can have up to four alternate
textures with a combined 16 MiB limit, in addition to its default texture.
Changing a palette needs room for the new texture before the old lease is
released. If the cache is full, reset the override before assigning a new one.
The engine releases an alternate texture when no graph uses it.

Shared edits normally appear on the next draw. If the engine cannot allocate
an update or raylib reports invalid texture metadata, the engine keeps the
last valid texture. It logs one warning per streak of failures and retries on
a later frame. Raylib does not report all driver upload failures. See the
[benchmark](../development/indexed-texture-benchmark.md) for the tested backend
and workload.

## Lua

Load the image in the function you pass to `start`. Draw it inside a process, before each `frame`:

```lua
local mv = require("malvado")
local image

local picture = mv.process(function()
    while not mv.key(mv.KEY_ESCAPE) do
        mv.draw_image {image = image, x = 40, y = 40}
        mv.frame()
    end
end)

mv.start(function()
    image = mv.load_asset("picture.png")
    local width, height = mv.image_size(image)
    print("Image size:", width, height)
    picture()
end)
```

After `mv.import_globals()`, use `draw_image { ... }` or `draw_sprite { ... }`
with the same options as the corresponding `mv` functions.

Both functions queue immediate drawing commands for the active process. The
commands follow call order and use that process's camera, scroll and clipping
region. They persist until the next activation, including across ticks when a
process runs at a lower FPS. A frozen process still draws its queued commands.
A sleeping process is hidden. Each command retains its source until the process
clears the command list or ends. Use `self.graph` to assign a graphic that the
engine draws automatically every frame.

Relative paths use the [game asset directory](asset-sources.md#game-asset-paths).
Loading a PNG raises an error when the file cannot be loaded or when no window is open. Immediate image and
sprite drawing requires a window and a loaded image.

Each Lua process has a `self.z` draw order, initially zero. Set it to a finite number to draw that process in front of lower values. Equal values use process creation order, so later processes draw on top. Changes take effect on the next render. This order applies to process draw commands; persistent text is drawn afterward. It does not change scheduler priority. In C, issue drawing calls in the order you want between `mv_window_begin` and `mv_window_end`.

## C

Include `malvado/platform.h` and link the raylib platform library. Open a window before loading an image. Check the result, and destroy the image before you close the window:

```c
MvImage *image = mv_image_load("picture.png");
if (image) {
    mv_window_begin((MvColor){0, 0, 0, 255});
    mv_image_draw(image, 40, 40);
    mv_window_end();
    mv_image_destroy(image);
}
```

`mv_image_load` returns `NULL` if loading fails or the window is not open. `mv_image_width` and `mv_image_height` return the dimensions in pixels, or zero for `NULL`. `mv_image_destroy(NULL)` is safe. Use the window and image functions on the window thread.

C programs can also create an image from packed RGBA bytes with
`mv_image_from_rgba(width, height, pixels, length)`. It requires an open
window, dimensions in 1–8192 and at least `width * height * 4` bytes. The
input is borrowed during the call; the caller owns the returned image and must
destroy it before closing the window. It returns NULL on invalid input or
failure. It is not available in headless mode.

## Draw part of an image

Use `source` to draw a rectangle from a sprite sheet. The draw position is the
location of the pivot, in world pixels with the process camera and scroll applied.

```lua
mv.draw_image {
    image = image, x = 120, y = 80,
    source = {x = 32, y = 0, width = 16, height = 24},
    pivot = "center", scale = 2, angle = 90
}
```

| Option | Value | Default |
| --- | --- | --- |
| `image` | Loaded image | Required |
| `x`, `y` | Finite pivot position | Required |
| `source` | Rectangle in image pixels | Full image |
| `pivot` | `"top-left"`, `"center"`, or a point with `x` and `y` | `"top-left"` |
| `scale` | Positive uniform scale | 1 |
| `angle` | Clockwise angle in degrees | 0 |

The source rectangle uses non-negative integer `x` and `y`, and positive integer
`width` and `height`. The entire rectangle must fit inside the image. Pivot points
are relative to the selected rectangle's top-left corner, in unscaled source
pixels. `"center"` uses half its width and height, including half pixels for odd
dimensions. Custom pivot coordinates can be fractional and can lie outside the
rectangle. Scaling and rotation use the selected pivot.

The transform must fit the native floating-point range, including the scaled
dimensions and pivot. Missing required fields, unknown fields, and invalid
values raise an error before any command is queued.

In C, pass an `MvImageRegion` and an `MvImageTransform` to `mv_image_draw_region` between `mv_window_begin` and `mv_window_end`. It returns 1 on success or 0 for invalid arguments. Use `mv_image_region_valid` to check the same arguments without drawing.

```c
MvImageRegion region = {32, 0, 16, 24};
MvImageTransform transform = {120, 80, 8, 12, 2, 90};
if (!mv_image_draw_region(image, region, transform)) {
    /* Handle an invalid region or transform. */
}
```

## Use an atlas

An atlas gives each region a stable numeric ID. Put the metadata in a JSON file:

```json
{
  "schema": 1,
  "kind": "graphics-library",
  "image": "sprites.png",
  "sprites": [
    {"id": 10, "name": "ship", "x": 0, "y": 0, "width": 16, "height": 24, "pivot_x": 8, "pivot_y": 12}
  ]
}
```

All fields are required except `pivot_x` and `pivot_y`, which default to zero. IDs must be positive and unique. Names must be unique. Regions must fit in the image. Names and image paths must be valid UTF-8 without ASCII control characters. Names have at most 127 bytes and image paths have at most 511 bytes. Lookups compare bytes exactly and do not normalize Unicode. It supports up to 4096 sprites and 1 MiB of JSON. It rejects unknown fields, duplicate keys, escaped zero bytes, and unescaped control characters in JSON strings. Outside strings, only JSON whitespace is accepted. Numeric fields must be exact integers, including when written with a decimal point or exponent. A literal backslash followed by `u0000` is allowed. This schema is separate from the Aseprite subset described below.

Load the atlas in your `start` function. The PNG path is relative to the JSON file:

```lua
local atlas = mv.load_asset("atlas.json")
```

Draw a sprite by ID inside a process:

```lua
mv.draw_sprite {atlas = atlas, id = 10, x = 120, y = 80, scale = 2, angle = 90}
```

`atlas`, a positive integer `id`, and the pivot position `x` and `y` are
required. The same transform limits apply as for `draw_image`. Scale defaults
to 1 and the clockwise angle defaults to 0 degrees. The sprite supplies its own
source rectangle and pivot. For trimmed frames the metadata positions the
visible pixels relative to the original canvas. The draw command retains the
atlas and its image. Unknown IDs, missing images, and invalid options raise
an error before a command is queued.

For C, include `malvado/atlas.h` and link `malvado_assets`. Pass the JSON bytes and image dimensions to `mv_atlas_parse`. Use `mv_atlas_find` to get a sprite's region and pivot, then draw it with `mv_image_draw_region`. The atlas owns its metadata; destroy it with `mv_atlas_destroy`. The image path from `mv_atlas_image` and the name in a copied `MvAtlasSprite` are borrowed and remain valid until the atlas is destroyed. Load the image yourself. `mv_atlas_count(NULL)` returns zero and `mv_atlas_image(NULL)` returns NULL. `mv_atlas_find` and `mv_atlas_find_name` return 0 for invalid pointers or an unknown sprite and leave the output unchanged. See the runnable [C atlas example](../../examples/c/atlas/README.md). The C parser does not need a window. To build it without Lua or raylib, configure with `-DMALVADO_BUILD_ASSETS=ON` and provide cJSON. The default C-only build keeps this optional library disabled.

## Animate an atlas

Schema 2 adds named animation sequences. Each frame refers to a sprite ID and gives its duration in milliseconds. For example, add this array to a schema 2 atlas that defines sprites 7 and 42:

```json
"animations": [
  {"name": "flash", "frames": [
    {"sprite": 7, "duration_ms": 100},
    {"sprite": 42, "duration_ms": 200}
  ]}
]
```

Schema 2 requires at least one animation. Names must be unique. Each animation needs at least one frame; the atlas can contain up to 256 animations and 4096 frames in total. Durations are integers from 1 to 3,600,000 ms. Unknown fields, duplicate names, and unknown sprite IDs are errors. Schema 1 remains unchanged.

Use `atlas_animation_frame(atlas, "flash", elapsed_ms, options?)` to find a sprite ID, then pass it to `draw_sprite`. Pass a finite time in milliseconds from 0 to 1e12, inclusive. Fractional times use the same frame boundaries as [automatic animation sampling](animations.md#explicit-sampling). The optional table accepts `loop`, which defaults to `true`. With `{loop = false}`, the query returns the last frame after the sequence ends. An unknown name, unknown option, or invalid argument raises an error. The caller supplies the time.

Use the same query as `mv.atlas_animation_frame(atlas, name, elapsed_ms, options?)` or `atlas:animation_frame(name, elapsed_ms, options?)`.

In C, `mv_atlas_animation_frame(atlas, name, elapsed_ms, loop, &id)` returns 1 on success. It returns 0 without changing `id` for an invalid argument or unknown animation. `loop` is 0 or 1. The atlas owns the sequence data.


## Use images and atlas sprites as process graphics

Assign a PNG image from `load_asset` directly to `self.graph`.
By default its position is the top-left corner. Automatic image
drawing starts after the process first activates. The process's `x`,
`y`, `angle`, and `size` transform the image, and its full dimensions provide
the default rectangular collider. Process defaults may share an image. The
process holds the image alive while its `graph` refers to it. Images still
require an open window and cannot be loaded in headless mode.

Use `graph(atlas, id_or_name)` to select a static sprite for `self.graph`. It uses the
sprite's region and metadata pivot for drawing and its rectangular collider.
Use [automatic animation](animations.md) to play a sequence on the simulation
clock.

```lua
local sprite = mv.graph(atlas, 42)
local Actor = mv.process(function(self)
    while true do mv.frame() end
end, {defaults = {graph = sprite}})
```

The legacy `frame()` draws its own image graph with its historical centered
pivot. That command is not drawn again by the automatic image graph path. The automatic
collider also uses a centered pivot while the process uses legacy `frame()`.
Legacy FPG sheets require an explicit collider.

## Import an Aseprite JSON array

For gameplay, pass the JSON path to `mv.load_asset("sheet.json")`.
For an in-memory import, call `mv.parse_aseprite(image, json)` with a managed
image and the JSON contents. Use `mv.parse_atlas(image, json)` for the Malvado
atlas schema. Both validate the image dimensions and retain the image.
Use the image named in the metadata. The parsers receive an image handle
and validate its dimensions without checking the filename.

```lua
local image = mv.load_image("sheet.png")
local file = assert(io.open("sheet.json", "rb"))
local json = file:read("a")
file:close()
local atlas = mv.parse_aseprite(image, json)
local id = mv.atlas_animation_frame(atlas, "default", elapsed_ms)
-- Inside a process: mv.draw_sprite {atlas = atlas, id = id, x = x, y = y}
```

The JSON must contain an array of 1–4096 frames, a `meta.image` path, and a `meta.size` object. The declared dimensions must match the loaded PNG. Frame names must be unique, valid UTF-8 strings without ASCII control characters, with at most 127 bytes; image paths must be valid UTF-8 without ASCII control characters, with at most 511 bytes. Name lookup compares UTF-8 bytes exactly and does not normalize Unicode. Each frame must be unrotated. For a trimmed frame, `spriteSourceSize` gives the crop offset and dimensions within `sourceSize`; the crop must fit the original canvas and match the atlas region. For an untrimmed frame the offset must be zero and the dimensions must match. Durations are integer milliseconds from 1 to 3,600,000. Frames receive IDs 1 through N in file order. Without a pivot slice, their origin is the top-left of the original canvas; the atlas uses a negative crop offset as its region pivot so drawing and rotations preserve that origin. Their durations form the `default` animation. The PNG pixels are not changed.

The importer accepts only scale `"1"` and, when present, format `"RGBA8888"`. Forward, reverse, `pingpong`, and `pingpong_reverse` frame tags become named animations. For example, frames 1, 2, 3 play as 1, 2, 3, 2 in `pingpong` and 3, 2, 1, 2 in `pingpong_reverse`. The cycle does not repeat an endpoint; one- and two-frame tags are supported. Each occurrence keeps that frame’s duration. As with other animations, non-looping playback holds the last frame in this sequence. Their zero-based `from` and `to` bounds are inclusive and must refer to exported frames in order. Tag names must be unique, valid UTF-8 strings without ASCII control characters, with at most 127 bytes, and cannot be `default`. The atlas supports at most 255 tags and 4096 animation frames in total, counting the default animation and each tag. Playback uses `mv.atlas_animation_frame` and its `loop` option. Imported tag repeat counts describe the tag and have no effect on playback. In C, `mv_atlas_animation_repeats(atlas, name, &count)` copies an explicitly supplied count (0–65535), returning 0 and leaving the output unchanged when it is absent or the tag is unknown. `mv.atlas_animation_repeats(atlas, name)` returns that count or `nil` if it is absent or the animation does not exist; names containing a zero byte raise an error. Aseprite stores this field as a decimal string; the importer rejects invalid or out-of-range values. Optional tag colors in `#RRGGBB` or `#RRGGBBAA` form are preserved. `mv.atlas_animation_color(atlas, name)` returns a new `{r, g, b, a}` table with channels from 0 to 255, or `nil` when the tag has no color or does not exist. A name with a zero byte raises an error. In C, `mv_atlas_animation_color(atlas, name, &color)` copies the color, or returns 0 without changing the output. A missing alpha defaults to 255.

A single slice named `pivot` can set a custom origin. Keys must have strictly increasing frame indexes within the exported frames. Before the first key, the origin is the top-left of the original canvas. Each key applies until the next key, and its bounds must fit the original canvas of every frame it covers. A key without a `pivot` point or with a zero width or height uses the default origin until the next key; zero-sized slice bounds indicate a hidden slice. A present point is relative to the slice; the importer adds the slice offset and subtracts each frame’s crop offset to obtain its atlas-region pivot. Optional slice colors use the same hexadecimal formats as tag colors. In C, `mv_atlas_pivot_color(atlas, &color)` returns that color or 0 without modifying the output when absent. In Lua, `mv.atlas_pivot_color(atlas)` returns a fresh `{r, g, b, a}` table, or `nil` if no color is present. The imported pivot applies to both `draw_sprite` and process graphics, including their automatic colliders.

Escaped zero bytes, unescaped control characters in JSON strings, non-JSON whitespace, other extra tag fields, nonempty layers, other slices, rotated frames, unknown fields, duplicate keys, invalid bounds, and metadata over 1 MiB are rejected. It does not import multiple slices, nine-slice centers, layers, or palette data. The automatic process collider covers the cropped rectangle, not the full original canvas or an alpha mask. It does not verify that `meta.image` names the supplied image. Use a suitable export without these features. The error identifies JSON-hash exports, unsupported pixel formats or scales, rotated frames, unsupported tags, multiple slices or pivot slices, and nonempty layers; other invalid or unsupported metadata uses a general error.

C programs can call `mv_atlas_parse_aseprite(json, length, width, height, &error)` without Lua or a graphics backend when asset support is enabled. The caller owns the returned atlas and destroys it with `mv_atlas_destroy`; the error, when provided, is a static string. `mv_atlas_find` returns `source_width`, `source_height`, `trim_x`, and `trim_y` in `MvAtlasSprite`. For the native atlas schema, source size equals the region and the trim offset is zero. Lua sprite drawing uses the crop offset. In C, `mv_atlas_find_name(atlas, name, &sprite)` copies the matching sprite and leaves the output unchanged on failure. The [Coric fixture](../../tests/fixtures/aseprite/coric/README.md) is an unmodified Aseprite export. The other test fixtures and the crop-and-pivot example are original Malvado data, not exports from Aseprite.


## Query atlas sprites

`atlas_sprite_info(atlas, id_or_name)` and `atlas:sprite_info(id_or_name)`
return a fresh table with `id`, `name`, region `x`, `y`, `width`, `height`,
`pivot_x`, `pivot_y`, `source_width`, `source_height`, `trim_x`, and `trim_y`.
Coordinates and dimensions are in pixels. Lookups by name and ID return the
same values. You can edit the returned table independently of the atlas.

`atlas_sprite_id(atlas, name)` and `atlas:sprite_id(name)` return the sprite ID.
Both queries return `nil` for a valid lookup that finds no sprite. Names are
exact and case-sensitive, and digit strings are names. Invalid types, names
with a zero byte, and IDs outside the positive integer range raise errors.

## Load an asset by path

After `import_globals()`, use `load_asset(path, options?)`. The explicit module
function is `mv.load_asset`. Both return the same managed image or library:

```lua
require("malvado").import_globals()
start(function()
  local icon = load_asset("icon.png")
  local hero = load_asset("hero.json")
  local enemies = load_asset("enemies.fpg")
end)
```

The loader recognizes PNG signatures, the supported 8-bit FPG signature, native
atlas schemas 1/2, Aseprite JSON-array exports, and version 1 converted-FPG
manifests. It checks JSON structure and then calls the existing native importer
for full validation. A `.json` suffix alone does not select a format. Unknown,
ambiguous, malformed and unsupported inputs raise errors. This does not support
native `.aseprite` files, folders as libraries, or mounted ZIP packages.

The optional `format` is `"png"`, `"fpg"`, `"atlas"`, `"aseprite"`, or
`"fpg-manifest"`. It selects the importer, which still validates the data.
For PNG process graphics, set `pivot = "center"` to rotate and collide around
the image center. The default is `"top-left"`. See [PNG pivots](#shared-png-textures-and-automatic-pivots).

Unknown options and format names raise errors. `transparent_zero` is an optional
boolean only for FPG input, defaulting to true for loaded library graphics.
Converted FPG PNGs retain the transparency already encoded by the converter.
The [FPG conversion functions](fpg.md#lua-conversion) take their own options.

Relative paths use the [game asset directory](asset-sources.md#game-asset-paths). Referenced atlas and manifest images
are relative to their metadata file, or use their explicit absolute path.
Sources must be readable, seekable files of at most 64 MiB; the native parser's
smaller metadata limits still apply. Asset-enabled builds use the shared
[native source and path service](asset-sources.md) for reading and routing.
Detection is a hint; the selected importer still validates the complete format.
An empty path, zero byte in a path, missing
file, read failure or changed source during reading raises an error.

Load visual assets during initialization after the window opens. With an open
window, libraries load their images and validate actual image dimensions.
Without a window, PNG loading fails; FPG and JSON libraries provide metadata
without loading images. Native-atlas bounds are then checked without a texture
size, and Aseprite uses its declared canvas dimensions. An atlas or manifest loaded this way does not later acquire textures
automatically. Use a new visual load when a window is available. FPG libraries
retain pixels and can convert them when a later explicit graph selection needs
an image.

Returned libraries retain the complete supported native metadata and existing
lookup functions: IDs, names/raw FPG bytes, palette/gamma, control
points, pivots, original/cropped sizes and animation timing. No metadata is
converted to a reduced Lua table. Lua references retain libraries and their
images; garbage collection and the existing process resource rules release
them. The low-level loaders and parsers remain available for advanced use.

## Select a static graphic

`graph()` selects one static graphic. This example uses the `sheet.json`
asset from the [Aseprite example](../../examples/aseprite/README.md). Place the
script beside its assets. Press Space to switch from frame `one` to the
`bounce` animation.

```lua
require("malvado").import_globals()
local atlas
local Player = process(function(self)
  self.file = atlas
  self.graph = graph("one")
  while not key_pressed(KEY_SPACE) do frame() end
  self.graph = animation("bounce")
  while true do frame() end
end)
start(function()
  atlas = load_asset("sheet.json")
  Player({x = 100, y = 100})
end)
```

Use `graph(selector)` inside the running process, or pass the library explicitly
with `graph(library, selector)` or `library:graph(selector)`. Both `mv.graph`
and `mv.graphics.graph` expose the same selector in asset-enabled builds.

- Atlases, including Aseprite atlases, accept positive integer IDs and exact,
  case-sensitive names. A digit string selects a name. Names cannot contain
  a zero byte.
- Binary FPGs and converted-FPG manifests accept positive integer IDs.

Missing sprites and invalid selectors raise errors. Assign standalone images
directly to `self.graph`.

The implicit call uses only the scheduled coroutine's `self.file`. Missing file
context or calls outside that coroutine raise errors. Explicit calls work
without a running process and ignore its contextual file. No shared default
library is stored globally. Both game entry forms use these same rules.

The result is immutable and reusable. A sprite's ID and name share the same
descriptor while it is in use. The descriptor retains its library and image.
Changing `self.file` affects later lookups only. Two processes can share one
descriptor, including when their file fields differ. Clearing/replacing a graph
releases its references when no other user retains it. A retained process handle
can retain its fields under the existing process lifetime rules.

Atlas graphs keep the existing trim and pivot calculation. FPG and converted-FPG
graphs use defined control point 0 as the pivot, or top-left when that point is
absent/undefined. The automatic collider uses those same bounds/pivots. Explicit
colliders and `collider=false` keep their established behavior.

Visual loads reuse the library's images. Graph selection from a low-level parsed
FPG can convert and cache its pixels when a window is open; index 0 is transparent
by default. Loaded FPGs use the loader's `transparent_zero` option. A manifest
parsed from JSON alone has no images; load its path with `load_asset` for visual
use. Headless selection creates static geometry without textures. An atlas or
manifest loaded without images must be loaded again for visual use; graph lookup
reports this limitation when a window is open. A descriptor never loads a new
image during rendering.

Modern selection uses `self.file` and `self.graph`. `self.fpg` and
`self.fpgIndex` retain meaning only in the explicit legacy compatibility profile.
See [automatic animation](animations.md) for `animation()` playback and explicit
time-based frame sampling.

## Shared PNG textures and automatic pivots

Repeated PNG loads share the native texture while it is alive. This includes
`load_asset`, `load_image`, and atlas/manifest image loading. Lua calls can return
different managed objects with their own drawing metadata; they retain shared
native image references. Ending the process that loaded one reference does not
invalidate another process's graph. The cache itself does not pin the texture.
Existing process/context resource ownership can retain references until cleanup.

The key is the normalized absolute file path (with symlink resolution on POSIX),
not file content. Equivalent relative/absolute paths share that key. A live
texture is a snapshot; changing the file does not reload it. Release its last
native reference before loading a changed version. RGBA-created images are not
file-cached. This does not add a hot-reload or asset-packaging system.

By default, an image assigned to `self.graph` keeps its top-left origin. Select a
centered pivot explicitly for rotating actors:

```lua
self.graph = load_asset("ship.png", {pivot = "center"})
self.size = 0.1
self.angle = 45
```

PNG `pivot` accepts `"center"` or `"top-left"`. Other values and non-PNG pivot
options raise errors. The center is exactly half the source dimensions, including
half-pixel centers for odd dimensions. Automatic drawing and collider inference
use the same pivot, rotation and scale. Pivot options belong to the Lua image
reference; two references to the same texture can use different pivots.
`draw_image` uses the pivot in its own options and defaults to `"top-left"`.
`draw_sprite` uses its atlas sprite's metadata pivot.

Automatic PNG colliders still cover the full rectangular source image. Transparency
or an outlined graphic does not imply pixel-mask collision. For gameplay, set an
explicit source-space circle/rectangle. The engine applies `self.size` and angle
once, including the collider offset. Do not scale the collider a second time.
See [Space Asteroids](../../examples/space_asteroids/) for shared centered sprites
with explicit source-space geometric approximations.

In C, each successful `mv_image_load` returns one owned reference, which can have
the same pointer as an earlier load. Call `mv_image_destroy` once per successful
load, before window close. One release leaves other references valid; the last
release unloads and removes the cached image. C callers continue to provide
pivots explicitly through `MvImageTransform`.

## PNG bytes in memory

`mv_image_from_png(data, length)` decodes PNG bytes with the native backend.
It needs an open window on the owner thread. The input is borrowed for the
call only. The returned image owns an independent texture and has no path
cache entry. Release it with `mv_image_destroy` before closing the window.

The input limit is 64 MiB. Image dimensions must be in `1..8192`. The native
loader checks the signature and dimensions before decoding. The backend
validates the encoded pixels; this API does not promise strict PNG archive or
checksum validation. Invalid input, missing graphics support and backend or
allocation failure return NULL. No file is opened.

Rust `Image::from_png(window, bytes)` uses this operation. It retains the window
and reports native failure as `Error::Platform`, like other image constructors.
The input bytes can be changed or released after success.

## Native image references

`mv_image_retain(image)` acquires one more reference to a live image, including
an uncached RGBA or PNG-buffer image. It returns 1 on success. NULL or reference
overflow returns 0 without changing the image. Destroy each acquired reference
once with `mv_image_destroy`. Retention does not copy pixels or retain the
window. Keep the window open until every reference is released, and use these
operations on its owner thread. Rust `Image::clone` already shares its safe
owner and needs no change.

## Native process image graphs

`mv_process_image_set(ctx, process, graphic)` selects an owned reference to an
image region. `MvImageGraphic` contains the image, region and signed pixel
pivot. The region must fit the live image. Pivots are finite doubles with
magnitude at most `FLT_MAX / 16`; fractions and points outside the region are
allowed. Non-finite or out-of-range pivots fail without changing the old graph.
The descriptor is copied. The caller keeps its original image reference.

A process has one selected graph. Assigning an image replaces a primitive or
previous image. `mv_process_graphic_set` replaces an image with a primitive.
`mv_process_graphic_clear` clears either kind. Replacement, process cleanup and
context destruction release the stored image reference. Failed assignment
preserves the old graph and caller ownership.

`mv_process_image_get` copies the descriptor and writes a presence flag. Its
image pointer is borrowed until replacement or process cleanup. Call
`mv_image_retain` before keeping it independently. When no image is selected,
the descriptor stays unchanged and presence is zero. NULL output pointers fail.
Invalid/foreign references return `MV_INVALID_ARGUMENT`; ended processes return
`MV_NOT_FOUND`. Other failures include allocation or reference overflow.

`mv_window_draw_process_graphics` draws primitive and image graphs in one native
z/creation-order pass. Native position, angle, scale, camera, region and scroll
apply to images. Sleeping processes are excluded; frozen processes stay visible.
The pass flushes queued texture uses before returning. The host can then clear
a graph or clean up its process in the same frame.
The default graph-bound collider uses the sprite region and pivot immediately.
Explicit local, disabled and fixed colliders keep their existing behavior.

The C host must keep the window open through process/context cleanup. Image
references do not retain a C window. Only the window owner thread may assign,
query, clear or draw image graphs. The unsafe Rust sys declarations are available;
safe Rust assignment retains a binding owner as described in the
[process sprite guide](rust-atlas.md#process-sprite-assignment). Lua image-graph
migration is still incomplete; existing Lua image graph behavior is unchanged. Automatic animation remains separate.

### Binding lifetime owners

`mv_process_image_set_owned` adds an optional owner to image assignment. Supply
both an owner pointer and a release callback, or supply NULL for both. Success
transfers that owner. Failure preserves caller ownership and does not call the
callback. Graph replacement, clear and process/context cleanup call it exactly
once, after releasing the graph's native image reference.

A binding can keep its image and window in this owner. The callback must not
unwind or call process/context operations. It may release the window after all
other platform uses have ended. This contract does not infer ownership for
ordinary C image references; `mv_process_image_set` keeps its existing behavior.

### Lua visual sprite storage

Lua process assignments of visual atlas and FPG sprites now select the same
native image graph as C. Assignment copies the sprite region and pivot and
retains the image. Unchanged reads preserve Lua userdata identity. A C graph
replacement is visible through `self.graph` and subsequent rendering, including
frozen processes. Native clear removes that Lua selection. Reconstructed Lua
sprite values retain their image through the existing resource manager.

Metadata-only sprites without a loaded image keep their headless behavior.
Whole-image Lua values use the same native storage, including fractional PNG
pivots. Legacy sheets and automatic animation retain their existing paths.

Visual sprite colliders use the selected native graph by default. Native image
replacement, position, angle and scale changes affect collision queries without
a Lua refresh, tick or render. Clearing the native graph removes that automatic
geometry. Lua local overrides, disabled colliders and invalid-property behavior
keep their existing precedence. Metadata-only and animation colliders keep
their existing paths.

### Lua whole-image graphs

Assigning a loaded PNG or FPG image directly to `self.graph` retains its native
image and copied full region/pivot. Centered odd-size PNGs keep half-pixel
pivots exactly. Unchanged reads return the original image userdata, so
`image_size(self.graph)` keeps working. A C replacement with a different region,
image or pivot returns a sprite view; native clear removes the selection.

Normal whole-image colliders derive from the selected native geometry. C image
and property changes are visible before a Lua tick or render. Explicit local
colliders, disabled colliders and invalid Lua property overrides retain their
existing precedence. Legacy whole-image collision centering and first-frame
render eligibility keep their existing rules. Sampled animation frames keep
their previous behavior; this migration does not advance animation in C.

The `palette` process field is reserved for indexed-image palette overrides;
do not use it as a custom process field.

The shared C/Lua visual check uses a generated solid red 3-by-5 PNG, a centered
pivot `(1.5, 2.5)`, frozen native replacement, immediate collision queries and
native clear. It runs with the atlas and FPG sprite fixtures and sanitizers.

## Native animated image graphs

`mv_process_image_animation_set` copies 1–8192 `MvImageAnimationFrame` values.
Each frame has an image-region/pivot descriptor and a duration in microseconds
from 1 to 3,600,000,000. Every image is retained before assignment commits.
The caller may release its source images and frame array after success.
The `_owned` variant also transfers an optional binding owner, with the same
success/failure rules as static image assignment.

Assignment selects frame zero and resets the bound native process clock.
The existing end-of-tick clock phase selects each subsequent image. The default
graph-derived collider is the fixed local union of all frames, matching the Lua
animation contract. No host frame pump or renderer
callback is needed. Rendering uses the existing native process pass, including
z order, transforms, camera, region and scroll. Sleep/freeze pause playback;
process cadence does not change speed. A non-looping sequence holds its end.

The bound clock uses positional graph IDs `index + 1`. Clock reads remain
available. Standalone clock assignment or clear returns `MV_BUSY` while the
animated image graph is selected. Replace it with a static graphic or call
`mv_process_graphic_clear` to stop playback and release frames. Graph replacement,
process return/kill and context shutdown also release the binding owner once.
Explicit local/fixed/disabled colliders keep their existing selection rules.

Invalid descriptors, rates, counts, durations, owner pairs, degenerate union
geometry or allocation failure
leave the previous graph and clock unchanged. Owner callbacks run only after a
successful transfer and after native image references are released. C hosts must
keep the window open through cleanup; bindings can retain it through the owner.
The process drawing pass flushes queued texture uses before returning, so
same-frame replacement remains safe. Loaded Lua animated descriptors reuse their
immutable definitions and copied frame views through this binding. Headless metadata descriptors keep their
existing clock-only path.
