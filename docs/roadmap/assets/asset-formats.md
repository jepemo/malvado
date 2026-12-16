# Asset format extensions

The [persistence roadmap](../persistence.md) discusses read-only mounts and keeps them separate from writable save data.

Status: future proposal.

Use editable PNG and JSON assets. The current [image contract](../../api/images.md)
defines the native atlas and Aseprite JSON-array subsets. The [FPG reader](../../api/fpg.md)
documents the supported 8-bit variant and its conversion to PNG and JSON.
Indexed PNG, Aseprite palette metadata, GPL/PAL variants, and loss reporting are
evaluated separately in the [dynamic palettes proposal](../dynamic-palettes.md).

## Asset pipeline and collections

**Goal:** make source assets portable and reliably available without requiring
an editor or a proprietary project format. A small game could keep `hero.png`
as source and load it directly; an export step could validate and cache a
platform-ready copy. This is a proposal, not current behavior.

Options include direct PNG loading only, or an optional pipeline that imports,
validates, converts, caches, watches and packages assets. Direct loading is
simpler; conversion can improve load time and support derived variants, but
requires cache invalidation and reproducible builds. Keep source files intact.
Coordinate runtime graphics libraries (#44) and reproducible builds (#93).

Asset collections could declare dependencies and support asynchronous preload,
progress, cancellation, failure reporting and custom loaders. Sketch:
`assets.load("level-1", { on_progress = show_progress })`. Define ownership,
portable identifiers, cleanup, and whether a failed reload retains the last
good resource. Collections should compose with the pipeline rather than become
a second unrelated asset model. Alternatives are explicit individual loads
and synchronous startup loading; these are easier to reason about but provide
less progress and dependency management.

Open questions: path normalization and traversal limits; cache keys and tool
versions; watch behavior on each platform; package manifests; variant selection
for scale, color depth and platform; async thread/owner rules; custom-loader
errors; and whether last-good retention applies to a whole collection or each
resource. Test clean builds, changed inputs, missing dependencies and corrupt
files. No asset pipeline or collection API is currently promised.

## Options to review

- Aseprite JSON-hash output, multiple slices, layers, nine-slice centers and
  more tag data. Select a small subset and define how the runtime preserves it.
- More FPG variants and writing. Treat reading and writing as separate
  decisions. Preserve IDs, control points and transparency. Document when
  indexed palettes or metadata cannot survive conversion.
- Runtime-mounted ZIP libraries and atlas packing. Define a manifest and
  limits for paths, entry counts and decompressed sizes. A delivery archive
  can contain an exported game folder today.
- Tilemap import. Tiled JSON provides several layer and property types, plus
  chunked infinite maps; evaluating it needs a defined supported subset. See
  [verified tool observations](../tools/external-tool-integration.md#verified-upstream-contracts-and-limits).
- Scene import from Blender/glTF and authored tilemaps are separate concerns;
  see [scenes and prefabs](scenes-and-prefabs.md) and
  [external tool integration](../tools/external-tool-integration.md).

## Verification

Start with licensed fixtures of known origin. Compare pixels and supported
metadata, and test errors for data the importer cannot represent. Verify
IDs, crop offsets, pivots, ownership and cleanup in the supported C, Lua
and Rust paths. Check installation and exports where the feature applies.
