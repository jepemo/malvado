# Future feature roadmap

This roadmap maps research, proposals, and open work by domain. A roadmap entry
is not a promise or a delivered feature. Issues track requested work; version
pages define approved delivery scope; research records evidence and options.
Many topics linked below are pending coordination with their open issues and do
not have a proposal document yet.

## Domain map

| Domain | Topics | Status and issue coordination |
| --- | --- | --- |
| [Architecture](architecture/) | [Modular architecture](architecture/modular-architecture.md), [Property metadata](architecture/property-metadata.md), [Runtime concurrency](architecture/runtime-concurrency.md), [Rust ergonomics](architecture/rust-ergonomics.md) | Research/proposals only. Modular work #92/#93 and #110–112; concurrency and metadata need scoped evidence. |
| [Research](research/) | [Research index and template](research/README.md), [BennuGD](research/bennugd.md), [Halley](research/halley.md), [Crown](research/crown.md), [Bevy](research/bevy.md), [Modular experiments](research/modular-architecture-experiments.md), [Physics libraries](research/physics-libraries.md), [API candidates](research/api-candidates.md) | Evidence and candidate review, not delivery commitments. API candidates coordinate #31–39, #43, #46; physics work #36/#38. |
| [Graphics](graphics/) | [Visual effects](graphics/visual-effects.md), [Graphics modes](graphics/graphics-modes.md), [Dynamic palettes](dynamic-palettes.md) | V1 visual properties are delivered and documented; V2–V6 and palette stages are proposals. #35 remains open and coordinates graphics candidates. |
| [Gameplay](gameplay/) | [Physics](gameplay/physics.md), [Spatial attachments](gameplay/spatial-attachments.md), [Input](gameplay/input.md), [Audio](gameplay/audio.md), [Timelines](gameplay/timelines.md), [Localization](gameplay/localization.md), [Observers](gameplay/observers.md) | Proposals; #36/#38 coordinate physics and attachments; #42 input, #40 audio and #41 timing remain pending. The 2D math/movement subset is documented in [gameplay math](../api/gameplay-math.md); this does not promote physics, pathfinding or collision response. |
| [Assets](assets/) | [Asset formats](assets/asset-formats.md), [Scenes and prefabs](assets/scenes-and-prefabs.md), [Dynamic palettes](dynamic-palettes.md) | Proposals; #39 persistence (see [phased roadmap](persistence.md)), #44 dynamic libraries, and #45 video. |
| [Tools](tools/) | [External tool integration](tools/external-tool-integration.md), [GUI](tools/gui.md), [Live editing](tools/live-editing.md), [Runtime protocol](tools/runtime-protocol.md), [Diagnostics](tools/diagnostics.md), [Project tools](tools/project-tools.md) | #47 logging and statistics; #98 visual debug overlay; #85 live editing; #93/#55/#54 project tools, including proposed future run-option precedence. |
| [Timing](timing.md) | Periodic timers, clock domains, simulation control, synchronization and timelines | #41 covers the T1 API and the T2–T5 proposals. |

Current shipped counters and logging are in the [diagnostics API guide](../api/diagnostics.md); future work remains a proposal.
| [Platforms](platforms/) | [WebAssembly](platforms/webassembly.md) | Proposal; validate platform capability before scheduling. |
| Examples | [Examples and minigames](examples.md) | Proposal; the visual debug overlay (#98) supports collision examples. |

## Cross-domain proposals and evaluations

| Topic | Goal | Status and dependencies |
| --- | --- | --- |
| [Native process inspection](architecture/property-metadata.md) | Inspect process state through native, language-neutral data | Proposal; coordinate with [runtime protocol](tools/runtime-protocol.md); retain the C core and process scheduler. |
| iOS feasibility | Establish whether a supported iOS target is practical | Research only; toolchain, signing, distribution and device evidence first. |
| LuaJIT evaluation | Measure a possible alternate Lua runtime | Research only; scheduler, coroutine cleanup, ABI, memory and game workloads. |
| [External Lua module and LuaRocks](../development/distribution.md#optional-external-lua-module) | Use Malvado from an existing Lua interpreter | Proposal; loadable C binding, Lua ABI checks and tested rockspec. |

Other pending coordination includes #39 persistence ([D1 status and D2–D5 proposals](persistence.md)), #40 advanced audio,
#43 [dynamic palettes](dynamic-palettes.md), and #46 networking. Do not treat an issue reference as
evidence that a topic is implemented or documented here. Historical issue
references are retained in the mapping below for traceability.

## Issue-to-topic migration map

Flat roadmap paths were removed. The following table maps them to their new
locations, relative to `docs/roadmap/`. Unchanged fragments belong to the new
path (for example, [GUI process instrumentation](tools/gui.md#g2-process-instrumentation)).
The former `live-editing.md#e1-live-built-in-property-editing` fragment was
renamed to [E1: live inspection and built-in property editing](tools/live-editing.md#e1-live-inspection-and-built-in-property-editing).

| Former file | Canonical file |
| --- | --- |
| `api-candidates.md` | [research/api-candidates.md](research/api-candidates.md) |
| `asset-formats.md` | [assets/asset-formats.md](assets/asset-formats.md) |
| `graphics-modes.md` | [graphics/graphics-modes.md](graphics/graphics-modes.md) |
| `gui.md` | [tools/gui.md](tools/gui.md) |
| `live-editing.md` | [tools/live-editing.md](tools/live-editing.md) |
| `modular-architecture-experiments.md` | [research/modular-architecture-experiments.md](research/modular-architecture-experiments.md) |
| `modular-architecture.md` | [architecture/modular-architecture.md](architecture/modular-architecture.md) |
| `physics-libraries.md` | [research/physics-libraries.md](research/physics-libraries.md) |
| `physics.md` | [gameplay/physics.md](gameplay/physics.md) |
| `project-tools.md` | [tools/project-tools.md](tools/project-tools.md) |
| `rust-ergonomics.md` | [architecture/rust-ergonomics.md](architecture/rust-ergonomics.md) |
| `spatial-attachments.md` | [gameplay/spatial-attachments.md](gameplay/spatial-attachments.md) |
| `visual-effects.md` | [graphics/visual-effects.md](graphics/visual-effects.md) |
| `webassembly.md` | [platforms/webassembly.md](platforms/webassembly.md) |

| Issue | Topic mapping |
| --- | --- |
| #110–112 | Modular architecture and modular experiments |
| #98 | [DBG2 visual debug overlay](tools/diagnostics.md#dbg2--visual-debug-overlay) |
| #93, #55, #54 | Project tools |
| #85 | Live editing |
| #47 | GUI process instrumentation; live editing; diagnostics (pending coordination) |
| #46 | Networking (pending); API candidates |
| #45 | Asset formats: video (pending coordination) |
| #44 | Asset formats: dynamic libraries (pending coordination) |
| #43 | Dynamic palettes (pending); API candidates |
| #42 | Advanced input (pending) |
| #41 | Timing (pending) |
| #40 | Advanced audio (pending) |
| #39 | API candidates, asset formats, live editing, persistence (pending), project tools |
| #38 | [Advanced collision](advanced-collision.md), API candidates, navigation (pending), physics |
| #37 | API candidates, navigation (pending) |
| #36 | API candidates, physics, spatial attachments |
| #35 | API candidates, graphics modes, live editing, visual effects |
| #31 | Delivered C/Lua/Rust gameplay math and movement docs; see [reference](../api/gameplay-math.md), [compatibility review](../api/compatibility.md#historical-gameplay-utility-review), and [candidate catalog](research/api-candidates.md). No release is assigned by this docs milestone. |
| #32 | CPU images that C, Lua and Rust games can edit and save, documented in [mutable images](../api/images.md#mutable-images). Image decoding in Lua and GPU canvases remain candidates in the [catalog](research/api-candidates.md). |
| #33 | Immediate 2D shapes in C, Lua and Rust, documented in [drawing](../api/drawing.md). Reusable graphics for the new shapes, polygon colliders and persistent drawing IDs are not delivered. See the [catalog](research/api-candidates.md). |
| #34 | Bounded desktop window-mode first block documented in [window modes](../api/window-modes.md); remaining startup options and resize/display behavior remain pending. No release assignment and issue remains open. |
| #143 | Managed project identity documented in the [manifest reference](../development/project-manifest.md), language guides, and project tools roadmap. |

This mapping does not change issue status or scope. Coordinate pending topics
with the relevant issue before creating new roadmap documents.

## Proposal status and maintenance

Mark each proposal as research, proposed, approved for a version, delivered, or
superseded. Keep delivered behavior in the public API documentation; a roadmap
proposal is not its source of truth. When status changes, record the evidence
and update the domain map. Preserve historical upstream revision URLs when they
identify the source of past research; update repository links to canonical
domain paths.

Keep the roadmap concise. Put detailed evidence in research notes and approved
delivery scope in version plans. Do not mark the topics in linked open issues
as delivered merely because an issue exists.

### Proposal template

- **Status:** Research, proposal, approved version, delivered, or superseded.
- **Goal:** The user problem and intended outcome.
- **Current boundary:** What the engine supports now and what remains unavailable.
- **Options and trade-offs:** Evidence, dependencies, and alternatives.
- **Acceptance:** Observable behavior and tests required before delivery.
- **Coordination:** Related issues and version plan, if any.

## Documentation

Use the [writing guide and templates](../development/api-documentation.md)
for new and updated documentation.

- Establish canonical examples and shared assets in [#63](https://github.com/jepemo/malvado/issues/63).
- Rewrite onboarding and tool guides in [#64](https://github.com/jepemo/malvado/issues/64).
- Add Learn coverage for advanced [input](https://github.com/jepemo/malvado/issues/42),
  [audio mixing](https://github.com/jepemo/malvado/issues/40),
  [spatial queries](https://github.com/jepemo/malvado/issues/38) and
  [runtime graphics libraries](https://github.com/jepemo/malvado/issues/44)
  as those APIs become available.
- Build on the [Dodge! tutorial](../site/tutorials/dodge.md) with future tutorials.
- Expand the [examples catalog](https://github.com/jepemo/malvado/issues/68).
- Apply the function template across the Lua API reference in [#70](https://github.com/jepemo/malvado/issues/70).
- Enforce reference coverage, runnable examples, and website checks in CI in [#71](https://github.com/jepemo/malvado/issues/71).

### Future gameplay recipes

- Object pooling when profiling shows that frequent creation and destruction
  are a bottleneck.
- Composition and components for actors that share behavior across roles.
- Spatial partitioning when a measured gameplay query needs it.
- Advanced animation and effects using the available animation and drawing APIs.
- Scene and level organization for games with shared assets and several areas.

Add more recipes when a recurring game problem has a small runnable example.

### Future playgrounds

Add these lessons after their engine behavior and runnable examples can be verified.

- Camera effects beyond delivered uniform zoom. The [camera navigation example](../../examples/camera-navigation/)
  covers translation, viewport clipping, zoom, and coordinate conversion.
  Rotation, smoothing, render-target effects, and automatic cursor anchoring
  remain separate proposals.
- Palette cycling. Keep pixel indices fixed and rotate the colors assigned to
  those indices. Verify a palette API before presenting the effect as supported.
- Easing curves and particles. Verify the APIs and choose an example that
  shows how each affects gameplay or drawing.
- In-browser game execution. Follow the [WebAssembly roadmap](platforms/webassembly.md)
  for running Malvado games in a browser.

## Promotion into a release

Choose a proposal when it is ready for implementation. Review it against a
real game use case and the current engine, then decide what to deliver.
Define the C, Lua and Rust paths and the applicable tests. Create a version
page in the [version plan](../versions/README.md) once its scope is agreed.

Record and fix reported defects as they arise. Include completed fixes in
the relevant release.
