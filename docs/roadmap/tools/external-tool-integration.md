# External tool integration

Status: research and proposal. External tools remain optional. Malvado should
prefer existing formats and command-line interfaces over rebuilding capable
tools, without making any tool a runtime requirement.

## Verified upstream contracts and limits

Fetched the primary documentation on 2026-12-01. These observations describe
upstream features, not Malvado compatibility.

- [Aseprite CLI](https://aseprite.org/docs/cli/) documents batch mode, sheet
  image plus JSON data export, `json-hash` and `json-array`, layer/tag/slice
  splitting, tag and slice listing, frame ranges, palette conversion, and
  padding/trim options. Exact option availability can vary by Aseprite version;
  the page itself marks some options with version introductions. It does not
  promise a stable Malvado importer contract or licensing terms for distributing
  Aseprite itself. Verify the installed binary/version and output metadata.
- The [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html)
  defines `extras` as application-specific data attached to glTF objects, and
  specifies scene/node hierarchies and transforms. It does not define a standard
  spawn-marker schema or require a loader to preserve unknown application data.
  Blender exporter behavior and round-trip retention of arbitrary extras were
  not verified from Blender's own manual in this check. Treat marker export as
  uncertain until tested with Blender-produced fixtures.
- [Tiled JSON map format](https://doc.mapeditor.org/en/stable/reference/json-map-format/)
  specifies map layers, including tile, object, image and group layers; typed
  properties; tilesets; object geometry; and optional chunked infinite-map data.
  JSON can be exported from the UI or with `--export-map`. Format version and
  capabilities vary by Tiled release. This is richer than a flat tile grid and
  needs an explicit supported subset and resource/path policy.
- [LuaLS VS Code extension](https://github.com/LuaLS/vscode-lua) distributes a
  Lua language server with navigation, diagnostics, type checking, completion
  and annotations. It is language tooling, not a Malvado debugger. VS Code's
  [debugging documentation](https://code.visualstudio.com/docs/debugtest/debugging)
  says other runtimes need a debugger extension; a `launch.json` alone does not
  create a debugger. The Malvado launch/debug adapter and source mapping remain
  unverified and would need a real runtime protocol and tested extension.

## Provisional workflow

A game might author sprites in Aseprite, tilemaps in Tiled, models in Blender,
and edit code in VS Code. A project command could validate/import those files
and report actionable errors; the game itself should still run from its
exported assets without those applications installed.

Consider Aseprite CLI export for sheets, tags, slices and palettes; Blender's
glTF extras for scene markers; and Tiled JSON layers and properties. See the
[asset formats](../assets/asset-formats.md) and
[scenes and prefabs](../assets/scenes-and-prefabs.md) proposals.

VS Code integration candidates include LuaLS metadata and launch/debug
configuration. Validate source links and the actual debugger protocol against
the [runtime protocol](runtime-protocol.md), [diagnostics](diagnostics.md),
[live editing](live-editing.md), and [project tools](project-tools.md). A
configuration file alone does not provide a debugger.

Optional candidates for investigation include LDtk, Pixelorama, Krita,
Audacity, Material Maker, and TrenchBroom. Compare formats and existing
automation before selecting any. Do not prescribe a preferred tool or add
mandatory dependencies.

## Constraints and open questions

For each integration, document license and redistribution terms, supported
platforms, executable discovery and user overrides, paths with spaces and
non-ASCII characters, version detection, missing-tool errors, process
termination, output validation, cache invalidation, and reproducibility.
Prefer explicit executable paths and clear diagnostics over silent discovery.
Decide whether each operation is a command, library, or project convention;
avoid hidden background services. Keep source assets and tool output separate.

Alternatives include manual export instructions, a user-configured external
command, or a built-in importer. Manual steps are portable but error-prone;
external commands preserve tool choice but vary by platform; built-in importers
reduce setup but increase maintenance and format scope. Select per concrete
workflow, not as a universal integration framework.

No external tool is bundled or required by this proposal. Related open issue
references include project tooling #54 and #93; they do not assign this work.
