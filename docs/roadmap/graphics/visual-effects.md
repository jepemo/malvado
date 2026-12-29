# Visual properties, effects and shaders

Authoritative debug overlays are a separate future workstream in the
[DBG2 diagnostics proposal](../tools/diagnostics.md#dbg2--visual-debug-overlay).

Status: V1 is delivered in the current native implementation; V2–V6 remain
proposals. No release is assigned. Reevaluate each phase under the
[roadmap promotion rule](../README.md#promotion-into-a-release).

## Current boundary

The engine has shared process graphs, ordered drawing commands, cameras, clips,
scroll and retained image resources. V1 now provides native process alpha, tint,
and blend. The [immediate shapes](../../api/drawing.md#see-through-shapes) use the
depth buffer of the window for see-through strokes, so a future render target
needs a depth buffer too. There is no public effect chain, shader resource, camera render-target
chain or Mode 9 material system. See the [visual properties lesson](../../../examples/visual-properties/README.md)
and [process particles lesson](../../../examples/visual-particles/README.md).
Both lessons have runnable Lua, C, and Rust versions.

The [optional virtual game resolution](../../api/window-modes.md) uses one
private target for the whole game on desktop GLFW. It does not expose a
general render target or deliver the camera effects proposed in V4.

## V1: fundamental visual properties — delivered

- **Goal/gameplay use:** change one actor's opacity, tint, or blend without
  changing an image or graphic shared by another actor (for example, a damage
  flash tint or ghost opacity).
- **Sketch:** Lua `self.alpha = 0.8; self.tint = {255, 136, 0}; self.blend = "add"`;
  C uses `mv_process_set_alpha/tint/blend`; Rust uses handle/context accessors.
- **Dependencies:** native process state and the 2D graph/command renderer.
- **Scope/exclusions:** copied per-process alpha, RGBA tint, and alpha/add/multiply
  blend; no effects chain, material system, camera target, lighting, or collision
  changes. Lua names are fields, not a new namespace.
- **Semantics/lifetime:** alpha is finite 0..1, tint channels are 8-bit, and
  blend has three named values. Defaults are 1, opaque white, and alpha blend.
  State lives with the process and is initialized before publication; assignments
  validate atomically. See [the public contract](../../api/process-visual-properties.md).
- **Profiles/evidence:** native desktop fixtures verified OpenGL 3.3 pixel
  output. GLES/Android and other profiles are not verified. There is no gamma
  conversion; integer channel quantization and blend factors are specified in
  the API guide.
- **Acceptance:** verified native getters/setters, invalid values, readback,
  spawn initialization, shared resource isolation, retained commands and pixels.
  This acceptance was exercised by native desktop fixtures; broader profile
  acceptance remains open.
- **Open decisions:** none required for this delivered scope; broader color
  management and 3D transparency remain future design questions.

These properties describe fundamental object appearance. Avoid duplicate
`fx.alpha` or `fx.tint` operations without a demonstrated semantic need.

## V2: a small process-effect set

- **Goal/use:** add reusable stylization such as grayscale for a disabled actor,
  dissolve for a defeated enemy, and flash for damage without backend controls.
- **Sketch/direction:** provisional `self.effects = {fx.grayscale(0.8),
  fx.dissolve(0.3), fx.flash(color, amount)}`; C should use explicit typed
  handles/results and Rust owned configuration, not copy Lua syntax.
- **Dependencies:** V1 and measured renderer/resource work.
- **Scope/exclusions:** named grayscale, dissolve, flash; process-level only.
  Keep `outline`, `blur`, `palette`, `hologram`, distortion, dithering,
  brightness and contrast deferred.
- **Semantics/lifetime:** define an immutable ordered bounded list; `nil` or an
  empty list clears it. Validate the entire candidate list before replacement,
  reject duplicates or document whether allowed, and leave old state unchanged
  on failure. Unsupported-feature errors must be explicit. Proposed order is
  source → effects → tint → alpha → blend. Preserve atlas UV selection,
  animation frame, rotation and scale; effect coordinates must be deterministic.
- **Profiles/dependencies:** record per-profile support and resource limits.
  Compare shader fusion with intermediate textures; fusion must preserve the
  declared order and transparent-edge behavior.
- **Acceptance experiment:** render fixed atlas and standalone fixtures with
  two actors sharing immutable effect definitions but independent parameters;
  compare pixels, command order, transparent edges, kill/clear cleanup, invalid
  atomic replacement, and batching/time/memory against baseline.
- **Open decisions:** effect identity and duplicate semantics, bounded list
  capacity, parameter ranges, whether effects can expand bounds, fusion policy,
  platform support, and whether an `mv.fx` namespace or globals conflict with
  existing names. Review `import_globals()` collision behavior before choosing
  any global exports. No `mv.fx` API is selected.

Additional candidates are brightness, contrast, outline, wave/distortion, palette
remapping, dithering, blur and pixelation. Inclusion here is not approval.
Do not assume one fragment shader or one render pass per effect.
Palette effects are staged in the [dynamic palettes proposal](../dynamic-palettes.md)
and must use this effects roadmap rather than a parallel effect system.

A mutable sketch is `local d = fx.dissolve(0); self.effects = {d}; d.amount = 0.5`.
Resolve the sharing ambiguity before implementation: immutable definitions may
be shared, while process parameter instances should normally be independent.
Decide whether assignment copies an instance or explicitly shares it. Specify
validation, snapshots, cleanup and editor-readable parameter metadata. Parameter
updates must not compile another shader unnecessarily.

## V3: custom shader resources and parameters

- **Goal/use:** let a game author create a hologram or other game-specific
  effect while receiving useful compile and parameter errors.
- **Sketch/direction:** Lua idea `local h = fx.shader("effects/hologram.frag",
  {distortion=0.03, scanlines=0.5, speed=2}); self.effects={h}`. C uses an
  explicit shader-program resource and typed parameter calls; Rust wraps owned
  resources and checked parameter updates.
- **Dependencies:** V2, per-profile capability survey and declared parameter
  schemas. The sketch is not a chosen filename or API.
- **Scope/exclusions:** bounded fragment-effect contract, not arbitrary pipeline
  stages, shader language, editor, hot reload, or unrestricted backend access.
- **Semantics/lifetime:** distinguish shared compiled program from per-process
  parameter instances. Define typed schemas, defaults, validation, texture
  ownership, time source, cache key/invalidation, limits, debug diagnostics and
  cleanup. Parameter edits must not recompile code.
- **Profiles:** investigate desktop, GLES, and later WebAssembly profiles; do
  not claim portability until tested. #19 desktop/GLES/WASM coordination is a
  dependency to resolve.
- **Acceptance experiment:** compile one hologram effect, share its program
  across two actors with independent values, measure compilation/cache and draw
  cost, test malformed source, wrong types, partial failure, process death,
  texture release and unsupported profiles.
- **Open decisions:** GLSL versus another representation, shader entry contract,
  typed uniform set, texture slots, time, cache policy and backend diagnostics.

## V4: camera output effects

- **Goal/use:** apply pixelation or vignette to a world camera while keeping HUD
  and text sharp; support a low-resolution canvas or split-screen view.
- **Sketch/direction:** provisional `camera.effects = {fx.pixelate(320, 180),
  fx.vignette(0.3), fx.scanlines(0.2)}`. C needs explicit target ownership and
  pass APIs; Lua should present a small camera option; Rust typed handles.
- **Dependencies:** a GPU canvas, which does not exist yet, and #34 virtual
  resolution. The delivered [mutable images](../../api/images.md#mutable-images)
  keep their pixels on the CPU and are not render targets. Build
  target/resolution infrastructure before effect consumers; settle startup and
  resize behavior first.
- **Scope/exclusions:** one bounded camera output experiment, not arbitrary
  render graphs, bloom, grading, or all-camera compositing.
- **Semantics/lifetime:** define fit, integer-fit, and stretch modes; logical
  coordinates and inverse pointer mapping; resize/recreation; output alpha;
  nested targets and feedback rejection; retained draw commands; HUD/text/fade
  inclusion; multiple cameras; Mode 9 depth and overlap order. Define ownership
  and cleanup of targets and intermediates.
- **Profiles:** test dimensions, target formats and limits per backend; report
  unsupported modes rather than silently changing output.
- **Acceptance experiment:** fixed camera scene at multiple aspect ratios and
  resize events; verify forward/inverse coordinates, integer fit, transparent
  output, HUD separation, nested/feedback errors, command lifetime, target
  cleanup, two-camera order, memory and frame cost.
- **Open decisions:** camera masks, world vs screen coordinate placement,
  retained target handle vs camera-owned target, alpha format, viewport scaling,
  multiple camera compositing and future depth buffer behavior.

## V5: Mode 9 adaptation

- **Goal/use:** apply a compatible dissolve to a billboard or mesh without
  pretending 2D blend rules define 3D rendering.
- **Sketch/direction:** `self.graph` for sprite and `self.mesh` for model with
  typed C handles, idiomatic Lua properties, and Rust resource types.
- **Dependencies:** reconcile this proposal with
  [graphics modes](graphics-modes.md); require model/mesh, material, lighting,
  and depth/sorting foundations first.
- **Scope/exclusions:** one proven compatible effect. No complete materials,
  lighting, skeletal animation, graph/billboard/mesh identity redesign.
- **Semantics/lifetime:** specify alpha test vs alpha blend, depth writes/tests,
  transparent sorting, draw order, material/effect precedence and unsupported
  combinations. Resource ownership follows the selected mesh/material contract.
- **Profiles:** document supported 3D renderer profiles and explicit unsupported
  feature errors.
- **Acceptance experiment:** compare effect and baseline on an opaque mesh and a
  transparent billboard; verify depth, sorting, cleanup, unsupported cases and
  pixel behavior on each claimed profile.
- **Open decisions:** mutually exclusive graph/mesh identity, billboard behavior,
  `self.material` override, effect/material order, sorting strategy and support
  for transparency with depth writes.

## V6: reload and editor consumers

- **Goal/use:** let a developer tune effect parameters and shader source while
  a game runs, without losing the last working effect.
- **Sketch/direction:** keep parameter editing separate from a chosen shader
  reload operation. C has explicit reload/result calls; Lua offers a clear
  resource operation; Rust typed resource methods. Coordinate with
  [live editing](../tools/live-editing.md) and [GUI plans](../tools/gui.md).
- **Dependencies:** stable schemas, resource identity and diagnostics from V3.
- **Scope/exclusions:** effect parameters and shader assets only; shader reload
  is independent of process-code reload. No general editor or implicit code
  reload.
- **Semantics/lifetime:** define schema compatibility, value preservation,
  synchronization, resource identity, file watching vs explicit reload,
  successful swap, last-good rollback after failure, and ownership during swap.
- **Profiles:** reload support depends on runtime file access and graphics
  backend; report limitations per profile.
- **Acceptance experiment:** edit a compatible value and shader, verify stable
  identity and values after successful reload; then introduce compile/schema
  errors and verify diagnostics plus last-good rendering. Test explicit and
  watching modes, concurrent render safety, release and rollback.
- **Open decisions:** who owns file watching, editor/runtime protocol, schema
  migration rules, synchronization point and reload signaling.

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
