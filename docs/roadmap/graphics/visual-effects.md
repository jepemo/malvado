# Visual properties, effects and shaders

Authoritative debug overlays are a separate future workstream in the
[diagnostics proposal](../tools/diagnostics.md#dbg3--authoritative-visual-debug-overlays).

Status: future proposal. Nothing on this page is implemented or assigned a
release. The [roadmap promotion rule](../README.md#promotion-into-a-release) applies:
reevaluate the API and technical design before implementation. Prefer a simpler,
consistent solution when actual architecture and game needs justify it.

## Current boundary

The engine has shared process graphs, ordered drawing commands, cameras, clips,
scroll and retained image resources. It has no public effect chain, shader
resource, camera render-target chain or Mode 9 material system. Existing primitive
colors are not a process tint API. No editor is required for these proposals.
All sketches below are provisional Lua, not runnable current examples.

## V1: fundamental visual properties

- **Goal:** change object opacity, tint and blending during play.
- **Scope:** direct process properties, initially for supported 2D graphs.
- **Sketch:** `self.alpha = 0.8; self.tint = "#ff8800"; self.blend = "add"`.
  Proposed defaults are 1.0, white and `"alpha"`; consider alpha/add/multiply.
- **Dependencies:** shared drawing and resource lifetime; define color parsing,
  numeric ranges, invalid values and applicable graph/command representations.
- **Acceptance:** an actor changes tint/opacity without changing its shared image;
  another actor using that image stays unchanged. Test blend pixels, ordering,
  cleanup and errors across C/Lua/Rust and supported backends.
- **Deferred:** effects, lighting, a complete material API and camera composition.
- **Questions:** color space, premultiplied alpha, propagation to commands, and
  Mode 9 interaction with transparent sorting, lighting and material overrides.

These properties describe fundamental object appearance. Avoid duplicate
`fx.alpha` or `fx.tint` operations without a demonstrated semantic need.

## V2: a small process-effect set

- **Goal:** add a useful visual transformation without exposing backend stages.
- **Scope:** select a small measured set, such as grayscale and dissolve.
- **Sketch:** `self.effects = { fx.grayscale(0.8), fx.dissolve(0.3) }`.
- **Dependencies:** V1, effect capabilities, owner-thread resource cleanup and a
  renderer experiment that measures batching, bounds and intermediate storage.
- **Acceptance:** grayscale works on an actor; two actors share immutable effect
  code while using independent amounts. Test invalid combinations, kill/clear,
  rendering order, transparent edges and errors without changing collision shape.
- **Deferred:** implementing every candidate, custom shaders and camera effects.
- **Questions:** ordered chains versus a simpler abstraction; list replacement;
  out-of-bounds effects; whether compatible operations can fuse without changing
  declared order; which effects require geometry or multiple passes.

Additional candidates are brightness, contrast, outline, wave/distortion, palette
remapping, dithering, blur and pixelation. Inclusion here is not approval.
Do not assume one fragment shader or one render pass per effect.

A mutable sketch is `local d = fx.dissolve(0); self.effects = {d}; d.amount = 0.5`.
Resolve the sharing ambiguity before implementation: immutable definitions may
be shared, while process parameter instances should normally be independent.
Decide whether assignment copies an instance or explicitly shares it. Specify
validation, snapshots, cleanup and editor-readable parameter metadata. Parameter
updates must not compile another shader unnecessarily.

## V3: custom shader resources and parameters

- **Goal:** implement a game-specific effect with useful diagnostics.
- **Scope:** a bounded custom-effect contract, not arbitrary pipeline access.
- **Sketch:** `local h = fx.shader("effects/hologram.frag", {distortion=0.03, scanlines=0.5, speed=2}); self.effects={h}; h.distortion=0.1`.
- **Dependencies:** V2, backend capability investigation and parameter schemas.
  The filename is illustrative; neither language nor representation is selected.
- **Acceptance:** two actors share compiled code but update independent parameters;
  malformed source and wrong parameter types produce actionable errors. Test
  partial-load failure, source release, process death and backend incompatibility.
- **Deferred:** unrestricted shader stages, a shader language, hot reload and IDE.
- **Questions:** GLSL versus other representations, portable profiles, compiler
  diagnostics, uniform types/defaults, texture inputs, time sources, caching,
  resource limits and a dedicated effect entry contract. Investigate before
  choosing GLSL, SPIR-V or a custom language.

## V4: camera output effects

- **Goal:** transform a complete camera output independently of object effects.
- **Scope:** one camera render target and a small post-processing experiment.
- **Sketch:** `camera.effects = { fx.pixelate(320,180), fx.dither(0.4), fx.vignette(0.3) }`.
- **Dependencies:** explicit render targets, pass lifetime and viewport composition.
- **Acceptance:** a camera's output is processed once; a selected HUD layer stays
  crisp. Test resize, nested scopes, transparent output and target cleanup.
- **Deferred:** bloom, grading and arbitrary multi-camera pass graphs until needed.
- **Questions:** regions/scroll, UI participation, intermediate texture ownership,
  multiple cameras, pass ordering and eventual Mode 9 depth buffers.

## V5: Mode 9 adaptation

- **Goal:** reuse effect concepts on appropriate 3D representations.
- **Scope:** adapt one compatible effect after Mode 9 foundations exist.
- **Sketch:** a sprite uses `self.graph` and a model uses `self.mesh`; either may
  select `self.effects = {fx.dissolve(0.5)}`. Resource strings are illustrative.
- **Dependencies:** model drawing, depth/transparency contracts and material rules.
- **Acceptance:** a dissolve works on both representations with clear capability
  errors for unsupported effects. Preserve depth, ordering and resource cleanup.
- **Deferred:** complete materials, lighting and skeletal animation just for effects.
- **Questions:** graph/mesh as mutually exclusive primary visuals; graph billboards;
  `self.material` as an optional surface override; interaction of alpha, lighting
  and surface shaders with additional effects. Materials and effects have distinct
  roles; no first 2D milestone requires a material framework.

## V6: reload and editor consumers

- **Goal:** edit parameters and shader source while inspecting a running game.
- **Scope:** evaluate shader reload independently of process-code reload.
- **Sketch:** existing effect properties remain editable; no reload call is fixed.
- **Dependencies:** stable runtime contracts, compiler diagnostics and an actual
  editor/inspection use case.
- **Acceptance:** compatible parameter values survive successful recompilation;
  failed recompilation reports errors and preserves the last usable effect.
- **Deferred:** Lua/Rust code reload and a general editor framework.
- **Questions:** file watching versus explicit reload, synchronization, compatible
  schemas and inspection of process/camera effect ownership.

C will use explicit handles, typed parameters and results. Rust will use safe
owned resources and idiomatic configuration. Neither binding must emulate Lua
property tables. All milestones need bounded game examples, behavior/resource
checks and graphics checks on their claimed platforms before promotion.


## Shared live workflow

Coordinate shader/resource reload and editor parameter views with the
[malvado-gui live workflow](../tools/live-editing.md). Asset and shader reload do not replace
process code or suspended execution state. Runtime parameter editing precedes
code reload and does not require declarative scenes.

## Related graphics candidates

### Particles: process ownership and rendering route

A process-owned emitter is a candidate for effects such as a debris burst when
an actor dies. Candidate controls include spawn rate or burst count, lifetime,
position/area, direction and speed ranges, acceleration, size/color/alpha over
life, rotation, texture/graph, looping, seed, pause/stop, and local/world
emission space. Define bounds, capacity limits, overflow behavior, deterministic
seeding, and whether stopping emission lets existing particles finish. These
are requirements to evaluate, not an API.

Two routes remain open: represent particles as ordinary processes (simple
process semantics and per-particle behavior, but potentially high scheduling
and draw cost), or batch particles inside an emitter process (lower overhead,
but less individual process identity and more renderer-specific limits). A
2D route can use graph/image particles and ordered draws. A 3D route needs
Mode 9 model/mesh, depth, camera, material and transparency contracts first;
do not imply that 2D batch support provides 3D simulation. Decide whether
emitters are attached to a process and cleaned up with it, or may be retained
independently with explicit handles. Coordinate with [Mode 9](graphics-modes.md)
and the [process lifecycle](../assets/scenes-and-prefabs.md#identity-lifecycle-and-ownership).

### Render targets, chains, masks and cameras

Render targets and effect chains are distinct from an individual process
effect. A provisional split-screen use case renders each player view to a
separate target, then composites both views. A minimap can render a world view
to a smaller target while the main camera renders the play area. A HUD can be
drawn after world composition so it remains crisp and is not included in the
world post-process chain. The existing V4 experiment is the relevant staging
point; do not jump to a general-purpose render graph.

Define target ownership (camera-owned versus explicitly retained handle),
resize/recreation behavior, format and dimensions, pass order, failure cleanup,
and who releases intermediate targets. Camera masks can select visible process
categories; they do not define depth testing, transparent sorting or draw order.
Consider distinct mask use cases such as excluding HUD from the minimap or
including a player marker only in the minimap. Keep visibility filtering
separate from camera depth and composition. Lighting/material systems remain
separate proposals and are not dependencies for the simplest 2D target.

### Picking, viewports, gizmos and visual checks

Picking maps a pointer position in a viewport to a candidate visible object.
Define which viewport/camera owns the input, coordinate conversion, clipping,
overlap/tie ordering, masks, and whether results are process references or
copied identifiers. A split-screen click must identify the viewport first; a
minimap click may map to world coordinates rather than select a process. Picking
must not create a second object identity or alter gameplay collision rules.

Editor gizmos (selection bounds, axes, handles) should be an optional tools
consumer of camera/viewport and transform data. Specify draw order and cleanup
without changing game state. Visual regression needs fixed assets, viewport,
backend, color/output settings and tolerances; tests should distinguish expected
pixel differences across backends. Headless checks can validate command/state
behavior, but cannot claim rendered pixel verification without a renderer.
Ownership of snapshots and temporary targets must be explicit.

### Animation staging

Stage 1 should build on current frame selection: named clips and playback
controls, with bounded events such as `footstep` for a named `run` clip. Define
clock source, event ordering (including skipped/looped frames), interruption,
and who owns the clip/resource. Stage 2 can evaluate transitions and blending
between clips. Stage 3 may consider state/animation graphs and skeleton/bone
animation only after model import and transform contracts exist. Code-driven
frame selection remains an alternative for small games; a clip-and-event
catalog is simpler than a visual graph authoring system. External-tool import
is optional; see [asset formats](../assets/asset-formats.md) and
[external tool integration](../tools/external-tool-integration.md).

These are candidates, not current behavior. Coordinate applicable graphics
work with #35 (A2–A5); do not infer scope or acceptance from those labels alone.
