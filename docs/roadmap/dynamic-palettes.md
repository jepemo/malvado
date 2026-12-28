# Dynamic palettes and indexed-color workflows

Status: P1 and P3.1 are implemented. P2, further P3 work, P4, and P5 are
proposals. This document does not assign releases.

## Goals and coordination

Dynamic palette work should let a game recolor actors and environments without
duplicating art, preserve indexed source data when useful, and support familiar
palette-file workflows with explicit loss reporting. Keep the process scheduler
and shared process graph model unchanged. Keep palette state and cleanup in
context-owned resource services at existing safe points.

The stages below are proposals, not commitments. P2 coordinates historical
image-operation candidates #32/#38; P3 is the indexed rendering experiment; P4
coordinates effect candidates #35; P5 evaluates format/editor interoperability,
including persistence #19/#39. The [asset formats proposal](assets/asset-formats.md),
[visual effects proposal](graphics/visual-effects.md), [live editing proposal](tools/live-editing.md),
and [API candidate catalog](research/api-candidates.md) remain related sources.
The pinned upstream inventories there are historical evidence. This proposal
does not edit, replace, or reinterpret those inventories as Malvado contracts.

Each stage requires a bounded game example and C, Lua, and Rust paths where
applicable. Names below are provisional. They are not available public APIs
unless separately implemented and documented in the current API reference.

## P1: palette resource foundation

See the [color API guide](../api/color.md) and [palette API guide](../api/palette.md)
for the current C, Lua, and Rust contracts.

## P2: CPU image color operations

**Use cases.** Replace an exact key color in a legacy sprite, remap a group of
colors for team variants, extract a compact palette for a small art tool, or
quantize a screenshot for a constrained target. Colorize can provide a simple
single-color treatment for monochrome artwork.

**Available base.** [Mutable images](../api/images.md#mutable-images) deliver
image creation, copies, pixel access and one upload for each group of edits.
The color operations below are still proposals.

**Provisional API sketches:** C `mv_image_replace_color`,
`mv_image_remap_colors`, `mv_image_extract_palette`,
`mv_image_quantize`, `mv_image_colorize`; Lua `image_replace_color(image, ...)`,
`image_remap_colors(image, ...)`, `image:extract_palette(options)`,
`image:quantize(options)`, `image:colorize(color, options)`; Rust
`Image::replace_color`, `Image::remap_colors`, `Image::extract_palette`,
`Image::quantize`, and `Image::colorize`. Names and return/ownership shapes are
open; method syntax is optional and must share the procedural implementation.

**Dependencies and ownership.** Depends on P1 color/palette values and current
image ownership. Operations should build a complete candidate before changing an
image; failure must leave the original intact. Decide copied result versus
explicit in-place mutation. Palette extraction returns an owned palette value;
quantization returns an owned image plus palette or an explicit result record.
No operation may retain caller memory. Release images and temporary buffers on
all errors.

**Semantics.** Define RGB and RGBA matching separately. Exact RGB matching must
say whether alpha is ignored; RGBA matching includes alpha. Tolerance must name
its metric, channel range, and inclusive boundary. A remap is a simultaneous
substitution against original source pixels, not a cascading sequence. Define
duplicate source colors and unmatched-color behavior. Transparent pixels must
not become visible accidentally: test zero alpha, partial alpha, and color-key
pixels. Quantization must specify palette size, alpha handling, tie breaking,
and deterministic output. Compare Bayer ordered dithering with Floyd–Steinberg
error diffusion using fixed fixtures; document that error diffusion can change
neighboring pixels and may require more work/memory. Colorize must state its
blend/alpha formula and color space.

**Constraints.** CPU operations may be costly for large images and should have
documented dimension/pixel limits and overflow-safe allocation. If an image is
GPU-backed, replacement must schedule a dirty upload or a new backing resource
at a renderer-safe point; never perform an implicit full upload per pixel.
Headless CPU operations should work without a graphics backend. Mobile limits
and allocation behavior must be measured, not inferred from desktop results.

**Exclusions.** No GPU shader effect, indexed texture renderer, palette cycling,
format importer, arbitrary image-processing graph, or hidden mutation of shared
image resources in this stage.

**Unresolved choices.** In-place versus copy results; color-distance metric and
tolerance units; unmatched mapping policy; palette ordering; quantizer algorithm
and default; dithering edge handling; alpha-aware color distance; upload batching
and image-size limits.

**Experiments and acceptance.** Use fixtures with duplicate colors, transparent
and semi-transparent pixels, alpha-zero hidden RGB, unmatched colors, and values
exactly at tolerance boundaries. Verify a three-entry remap swaps colors in one
pass without cascading. Compare Bayer and Floyd–Steinberg output byte-for-byte
across repeated runs, measure time and peak memory at small, typical, and maximum
supported dimensions, and verify one dirty upload per completed mutation (or a
documented replacement upload). Test allocation failure, invalid options,
headless operation, shared-image isolation, and unchanged source on failure in
C/Lua/Rust. Acceptance requires deterministic fixtures, bounded work/memory, and
no per-pixel GPU upload.

## P3: indexed images and per-process palette rendering

Palette indices must never be interpolated. Interpolate or filter color values
after palette lookup instead, if the selected rendering path supports it.

**Use cases.** Animate water or fire by cycling entries without rewriting image
pixels; give two enemies different team colors while they share one graph; and
retain the original indices of a classic indexed sprite sheet.

**P3.1 implemented.** The C
platform API provides `mv_image_from_indexed_png` and
`mv_process_image_palette_set/get`. Lua provides `load_indexed_image(path,
source_palette)` and the process `palette` property. A process palette is a
retained, shared mutable handle; edits are visible to every process using that
handle. Setting it to `nil` restores the image's source colors. Palette count
must match, and the override is valid only for indexed image graphs. The
raylib backend keeps indexed pixels and expands palette variants to textures;
this is not a GPU index-texture shader. `examples/indexed-palettes/` shows two
actors sharing a changing palette and a third actor switching among three
palettes. All three use a two-frame indexed atlas. C, Lua, and Rust reuse the
existing region/frame paths. See the [image guide](../api/images.md#indexed-sprites)
for the current contract and limits.

**Dependencies and ownership.** Depends on P1, image/graph lifetime, animation,
batching, and renderer-safe upload/resource services. The graph retains its
palette and releases it when the graph ends. The image retains its source
palette. Palette changes are read when rendering the graph; shared references
therefore update all users. Resources remain owner-thread operations.

**Semantics and rendering details.** Preserve original indices through trim and
frame selection. Define pivot and animation metadata independently of palette
data. Check batching when actors share an index texture but use different
palettes; palette identity may split batches. Define filtering, rotation,
scaling, texture coordinates, edge sampling, alpha, palette entry count and
out-of-range index behavior. Compare GPU lookup with CPU cache for image memory,
palette update cost, draw calls, frame time, and cache invalidation. Support a
measured desktop path and a documented mobile fallback; never silently change
visual output or exceed declared texture-unit/texture-size limits.

**FPG compatibility boundary.** Preserve the FPG reader's existing contract:
original indices, channel shift-left 2 conversion, raw gamma/control points,
and explicit `transparent_zero` behavior remain as documented in the
[FPG guide](../api/fpg.md). Do not alter the existing `fpg_palette` contract.
Test transparency against each FPG variant and do not infer that index zero is
always transparent. Indexed PNG and Aseprite import/manifests are separate
interchange candidates; verify whether their metadata can retain indices,
transparency, frame bounds, trim and pivot without lossy conversion.

**Exclusions.** No general material system, 3D palette mapping, arbitrary shader
API, or change to the FPG reader's color conversion contract. Palette masks are
not a replacement for collision masks; keep mask independence explicit with
collision #38.

**Remaining questions.** The current renderer uses CPU-expanded palette
variants; a GPU lookup path and performance thresholds remain open. The loader
supports exact opaque RGB matching and fully transparent pixels, but not partial
alpha or PNG palette metadata. Further Aseprite metadata support, filtering,
batching, and measured mobile limits remain open.

**Experiments and acceptance.** Existing tests render a shared image on actors
with different and shared palettes and verify mutation, transparency, validation,
and cleanup. The runnable Lua example demonstrates shared updates. Additional
measurements should render a shared animated graph on actors with distinct
palettes and on multiple actors with one live shared palette.
Cycle entries while retaining pixel indices; compare GPU and CPU output exactly
for nearest filtering and document any supported filtered differences. Measure
desktop and mobile-class target frame time, memory, upload bytes and batch/draw
counts against RGBA baseline at fixed image sizes and actor counts. Include
trimmed animation frames, pivots, rotation, scaling, filtering, alpha-zero and
partial-alpha cases. Verify palette default/nil/snapshot behavior, process and
context cleanup, unsupported-profile fallback, limits, and unchanged legacy
`fpg_palette` results. Acceptance requires reproducible measurements and no
regression beyond agreed thresholds, which remain to be set from device data.

## P4: palette effects through the effects roadmap

**Use cases.** Apply a flash or limited-color look to one actor, transition a
scene palette, or apply a screen-wide grade while keeping HUD drawing separate.

**Provisional direction.** Add a palette operation such as `fx.palette(...)`
through the existing [visual effects roadmap](graphics/visual-effects.md), not a
parallel effect system. Candidate sketches: C typed effect configuration,
Lua `self.effects = {fx.palette(palette, options)}`, Rust owned effect config.
Keep palette effects distinct from V1 process tint and from P3 indexed texture
selection unless experiments prove one shared primitive fits both.

**Dependencies and ownership.** Depends on the applicable V2 effect list and
resource semantics; camera-wide use also depends on V4 render targets. Define
immutable palette snapshots versus live references, per-process parameter
ownership, ordered effect composition, atomic replacement, cleanup, and failure
rollback. Render-target support is a prerequisite for camera output, not for a
bounded process effect.

**Semantics and constraints.** Decide whether operations interpolate in encoded
sRGB, linear light, OKLab, or a hue-preserving path. Define LUT size/interpolation,
alpha preservation, dithering space/seed and deterministic behavior, transitions
over a documented time source, and fallback when shaders/LUT textures are
unsupported. Specify order relative to source sampling, tint, alpha, and blend;
preserve trim, pivot, animation, and transparent edges. Avoid shader compilation
for parameter updates. A CPU fallback must have measured bounds and equivalent
declared semantics.

**Exclusions.** No general color-management framework, arbitrary post-process
graph, camera render target before V4, or implicit alteration of image pixels.

**Unresolved choices.** Snapshot/live reference default, operation ordering,
color space and hue path, LUT dimension/format, dither mode and seed, transition
clock, alpha policy, CPU fallback, and process-only versus camera effect scope.

**Experiments and acceptance.** Compare reference CPU outputs and rendered output
for fixed ramps, skin-tone/hue fixtures, gradients, transparent edges and
animated palettes. Test snapshots remain stable while live references cycle;
test ordering against tint/alpha/blend and multiple effects. Measure shader/LUT
compile/cache cost, GPU time, memory, batch impact, CPU fallback time and desktop
plus mobile profile behavior. Verify effect replacement is atomic and resources
release after clear, process death and context shutdown. Set numeric performance
budgets from these measurements before promotion.

## P5: PAL formats, interchange, and editor workflow

Evaluate dominant-color palette generation as part of this stage, including
deterministic ordering, alpha handling, and bounded image-processing cost.

**Use cases.** Import a palette from a licensed legacy game asset, edit a
palette in an external pixel-art tool, and see an indexed sprite update during
development without restarting the game.

**Provisional direction.** Evaluate GPL and specifically named PAL variants,
indexed PNG and Aseprite interchange, plus editor live reload. The file APIs
should name format/variant and direction rather than imply universal `.pal`
compatibility. Candidate C `mv_palette_load_*`/`save_*`, Lua
`palette_load(path, {format=...})`, Rust `Palette::load_*`, and an explicit
development reload operation are sketches, not selected APIs.

**Dependencies and ownership.** Depends on P1 palette values, P2 conversion
operations, and P3 indexed image semantics where preserving indices is required.
Coordinate with [asset formats](assets/asset-formats.md), [live editing](tools/live-editing.md),
and persistence #19/#39. Loaded palettes are owned resources; reload validates
a complete candidate and swaps at a safe point, retaining the last good resource
on failure. Saving must not modify the source image implicitly. Define path,
watcher, debounce, shutdown, and asset identity ownership.

**Semantics and constraints.** List exact GPL/PAL variants, byte order, header,
entry count, channel depth, alpha and encoding. Parse strictly: reject truncated,
oversized, malformed, or unsupported records with useful errors. Report lossy
conversion and dropped information (indices, transparency, control points,
metadata, animation/frame association) instead of silently discarding it.
Define alpha defaults and whether file alpha survives each format. Define
metadata preservation and deterministic save output. Editor reload should use
last-good rollback, avoid races with partial writes, and work only where runtime
file access and graphics update are supported.

**Exclusions.** No promise that every `.pal` file is the same format; no
proprietary editor protocol, general asset database, arbitrary metadata
round-trip, or code reload. Do not assign new releases or issue status here.

**Unresolved choices.** Which GPL/PAL variants have real licensed fixtures;
read-only versus write support per variant; strict versus explicitly lossy
conversion mode; metadata schema; alpha interpretation; source-path identity;
watcher ownership and debounce; persistence of edits; platform file access and
last-good retention granularity.

**Experiments and acceptance.** Build a fixture matrix for each named variant
with provenance and expected bytes/pixels. Test valid, truncated, malformed,
oversized, unsupported, alpha, metadata, duplicate-entry and trailing-data
cases. Round-trip supported fixtures byte-for-byte where promised; otherwise
compare values and emit precise loss reports. Test indexed PNG/Aseprite import
against P3 index, trim, pivot, transparency and animation fixtures. Exercise
editor live reload with valid edits, partial writes and invalid edits; the last
good palette must remain visible and shared users must update according to the
chosen snapshot/live-reference rule. Verify save/load persistence across restart
where #19/#39 contract permits, C/Lua/Rust ownership and errors, and platform
capability reporting. Acceptance requires format-specific conformance fixtures,
deterministic results, explicit loss reporting, and no stale resource after
reload or shutdown.
