# Modular architecture (MOD0–MOD5)

**Status:** architecture proposal with implemented MOD1/MOD2 native C composition evidence; remaining MOD3–MOD5 items are proposals.
MOD0 evidence is pinned to [`dc29da8ea3834839774d5ed46b6121601d8115e2`](https://github.com/jepemo/malvado/tree/dc29da8ea3834839774d5ed46b6121601d8115e2).
The [companion experiment report](../research/modular-architecture-experiments.md)
contains earlier experiment results. Current CMake targets and public headers
are the source of truth for implemented boundaries.

## Summary

Keep one native scheduler and the familiar standard game facade. First make
internal/public-header boundaries explicit, then move representative optional
state behind a compatible facade. Prefer small state owned by each context and
the existing process identity. Consider a lazy keyed sidecar or fixed sidecar
for the first experiment; defer typed extension slots until evidence requires
them. Keep graphics, input and audio services shared where the backend requires
it. Do not add a public plugin ABI, ECS, or a second scheduler.

This is a recommendation for staged investigation, not a decision to implement
these interfaces. A standard game should not need module setup. Selective
builds, runtime availability, source namespaces and exported package contents
are separate concerns and must be measured and described separately.

## Provisional build profiles

Use a small set of profiles to explain likely user needs, not a feature-key
schema. Names and boundaries are illustrative; this proposal does not select
configuration keys, ABI or capability storage.

| Profile | Intended use | Candidate composition |
| --- | --- | --- |
| Default | The ordinary game path | Standard facade and the currently supported default services; no module setup by the game. |
| Minimal | Process-only or headless tools and games | Core process behavior without a graphics backend; exact service closure needs implementation evidence. |
| 2D | Ordinary graphical games | Default process behavior plus supported 2D graphics, input, assets and optional audio. |
| 3D | Games using a future 3D runtime | 3D services and their declared dependencies; this is not a claim that Mode 9 is currently delivered. |
| Headless | Tests, servers or batch tools | No window or renderer; retain only services that have a meaningful headless implementation. |

These are not necessarily five separate binaries or mutually exclusive build
targets. For each capability, record independently: whether it is available in
the built SDK, whether it is initialized for this runtime, and whether the
language facade exposes an import or API for it. CMake targets, Cargo features
and Lua module tables can differ in syntax while describing the same available
behavior. See issues [#92](https://github.com/jepemo/malvado/issues/92) and
[#93](https://github.com/jepemo/malvado/issues/93) for related modular work.

The MOD experiments are evidence about current boundaries, not a mandate to
adopt future profiles or storage mechanisms. The installed process archives
and their limits are described below.

## Evidence and scope

The audit and measurements below describe the pinned revision only. The
companion report records a macOS arm64/AppleClang Release build: C-only passed
102/102 CTest cases; Lua headless passed 233/233; visual testing passed 63/65.
Debug builds, with assertions enabled, passed 102/102 C, 233/233 headless and
65/65 visual tests. The two Release-only failures and the relevant test
setup are recorded in the companion report. A real Catch! run
was bounded to three seconds after successful window/GL startup; it was not a
full play-through. Animation was separately compiled and tested as a 2,144-byte
archive. The C-only `malvado_core` archive was 84,544 bytes, and the internal
`Process` record measured 464 bytes on that host. These observations are not
performance claims or proof of full scheduler/backend separation.

The current CMake source list (`CMakeLists.txt`, `malvado_core`) puts
`text.c`, `graphic.c`, `animation.c`, `camera.c`, `collision.c`, clock,
scheduler, context, path, process and entropy in one static target. Assets and
the raylib/headless platform targets are separate, but the platform target
links the core. Public C headers live under `src/include/malvado/`; CMake
installs that directory and exports `Malvado::core`, plus a separate graphics
export when raylib is built. `process.c` directly includes collision, graphic,
camera, text and animation interfaces, plus scheduler and entropy internals.
Its single translation unit references scheduling, collision, camera, graphic,
text and animation symbols. Moving the file intact would therefore not create
a useful scheduler-only archive. `context.c` depends on clock/process manager
and path resolution. The companion report records `nm` evidence for these
direct object references and the animation-only link test; this is not a full
transitive dependency closure for every platform.

Public C headers use opaque context/handle types for managed objects (for
example `MvContext` in `src/include/malvado/malvado.h`); public value structs
such as colors and options have ordinary C layouts. Opaque handles do not make
public struct layouts ABI-free. Rust FFI checks selected layouts and SDK
version (`bindings/rust/malvado-sys/src/lib.rs` and `build.rs`), so changes to
public structs still need ABI review.

The public C API groups much of its surface in `malvado.h` and includes
capability headers such as `camera.h`, `collision.h` and `graphic.h`; inspect
their include relationships before target extraction. Contexts, process
handles, resources and managed capability objects are opaque, but public value
and configuration structs are not. Opaque handles do not make all public types
independently versionable.

`Process` holds identity, genealogy, callbacks, messaging, and shared transforms.
Camera and view state, retained draw commands, text, and graphics and collision
state live in separate services. `MvContext` also holds game and asset paths
(`src/core/process.c`, `src/core/context.c`). A headless build still links
the capability services. It does not need a graphics backend.

The architecture guide describes C, Lua and Rust as facades over one native
scheduler (`docs/development/architecture.md`). Lua registration and coroutine
adaptation are in `bindings/lua/runtime.c` and `bindings/lua/globals.c`; the
runner owns a VM and adapts coroutines to process steps. Rust has a safe crate
and raw FFI crate under `bindings/rust/`; `malvado-sys/build.rs` requires an
installed SDK prefix, invokes CMake to build and probe native components, and
checks that selected archives remain under that prefix. It is not simply a
link to a Rust-bundled source tree. Its ABI/version checks are part of the SDK
contract. Current Rust feature names are in
[`Cargo.toml`](../../../bindings/rust/malvado/Cargo.toml). The current CMake
configuration has `MALVADO_BUILD_LUA`, `MALVADO_BUILD_RAYLIB` and
`MALVADO_BUILD_ASSETS`; assets default on for Lua or raylib. The raylib target
bundles window/drawing/input/audio integration, so its present target boundary
does not promise independent backend libraries for those services.
Rust has compile-time gates for `asset`, `atlas`, `audio`, `drawing`, `fade`,
`font`, `fpg`, `image` and `window` in `bindings/rust/malvado/src/lib.rs`;
`collision`, `camera`, core process APIs and parts of `graphic`/`text` remain
available without those features. Current availability is not yet a strict
core-only API split.

The native host CLI is built from `tools/cli/` only for eligible native host
SDK builds; it is not required by C-only or cross-compiled runtime builds.
Android builds add platform sources and install an Android runtime component.
Desktop launchers are `src/game_main.c` and `src/native_game_main.c`; export is
gated by raylib/static SDK and install-layout constraints in `CMakeLists.txt`
and `tools/cmake/cli.cmake`. Android assembly uses `src/android_game_main.c`,
`tools/android_export.py` and the `malvado_add_android_game` helper in
`tools/cmake/MalvadoConfig.cmake.in`. WebAssembly remains a separate
proposal (`webassembly.md`), not evidence of a current portable module-linking
mechanism. Installed targets, Rust sources and SDK identity metadata are
handled by CMake's install/export rules and `tools/cmake/MalvadoConfig.cmake.in`.
These details make SDK profile and export footprint a packaging question, not
something solved by a Lua namespace or Cargo feature alone.

Backend state is not uniformly context-owned today: `src/platform/raylib.c`
has file-static image and music registries, text/input queues and drawing
state, plus a thread-local owned GLFW window; `src/platform/input.c` keeps a
shared input snapshot. Android window/audio adapters also retain process-wide
app/focus state. These facts constrain multi-context and multi-device claims.
Diagnostics are split across C result codes, Lua `luaL_error`/runner stderr
paths and Rust `Error` conversion; future module errors should distinguish
build-time absence, runtime initialization, backend failure and ABI mismatch.

### Current boundaries diagram

```mermaid
flowchart TD
  C[C callers] --> Core[Malvado::core: self-contained standard composition]
  C --> Process[Malvado::process]
  C --> ProcessGraphics[Malvado::process_graphics + transitive process]
  Lua[Lua game] --> Launcher[malvado-run or malvado-game]
  Launcher --> LuaBind[Lua VM + coroutine adapter]
  LuaBind --> Core
  Core --> Scheduler[One process scheduler]
  Core --> Services[Context-owned capability services]
  LuaBind --> Platform[raylib or headless platform target]
  LuaBind --> Assets[malvado_assets + cJSON]
  Rust[Safe Rust crate] --> FFI[Raw FFI + ABI checks]
  FFI --> Core
  FFI -->|graphics feature| Platform
  FFI -->|assets feature| Assets
  Host[Host loop drives ticks and frames] --> Core
  Host --> Platform
  Platform --> Raylib[raylib: window, drawing, input, audio]
  Platform --> Core
  Assets --> Core
  CLI[Host Rust CLI] --> Launcher
  CLI --> Export[Desktop project and player export]
```

`Malvado::process` is the selective scheduler/process archive and provides
`mv_process_context_create`. `Malvado::process_graphics` transitively links
process and adds graphics, animation and collision, providing
`mv_process_graphics_context_create`. It excludes drawing, text, cameras and
raylib. `Malvado::core` remains a self-contained standard archive, and there
is no separately installed presentation target. Do not mix the overlapping
archives in one executable; link `Malvado::core` if both context types are
needed. The existing `Malvado::graphics` raylib group, assets and hosts are
unchanged. A missing context capability is reported as `MV_INVALID_ARGUMENT`
by capability-dependent `MvResult` APIs; this is not a new status and does not
describe all scalar or internal functions. Build/link availability, runtime
activation and language binding availability remain distinct.

## Proposed boundary and dependency direction

Keep the intrinsic runtime small: context identity, process creation and
termination, one scheduler, logical clock, genealogy, messages/signals,
generic owned resources and basic inspection. Treat transforms as an
unresolved shared primitive: some game APIs rely on flat `x`/`y` properties,
but this does not justify retaining camera, draw, animation or collider
responsibilities in scheduler code.

Official optional capability families are candidates, not a requirement for
one library per family: spatial attachments; graphics/window/camera/text;
animation; assets; input; audio; collision; physics; navigation; networking;
storage; video; advanced diagnostics. Generic math, geometry, color and path
helpers should live in a small common layer only where more than one consumer
needs them. Clock and platform services need an explicit distinction: logical
tick time belongs to the runtime; wall clock, wait, input sampling and device
services are host/platform responsibilities. Do not make input or audio depend
on drawing merely because raylib currently groups them.

External dialogue, procedural-world, RPG, behavior-tree and similar gameplay
frameworks should build on public process/capability APIs. They do not become
scheduler responsibilities. Existing proposals should state their dependency
on capability APIs, rather than importing new module dependencies into the
scheduler: see [spatial attachments](../gameplay/spatial-attachments.md),
[physics](../gameplay/physics.md), [graphics modes](../graphics/graphics-modes.md),
[live editing](../tools/live-editing.md), [project tools](../tools/project-tools.md),
[distribution](../../development/distribution.md), and
[diagnostics #47](https://github.com/jepemo/malvado/issues/47).

### Target direction (provisional)

```mermaid
flowchart TD
  Host[C / Lua runner / Rust host] --> Facade[Standard facade or selected API]
  Host --> Core[One context + one scheduler + identity]
  Host --> Optional[Selected capability adapters]
  Host --> Services[Backend-owned services]
  Optional -->|Core interfaces and safe points| Core
  Optional --> Services
  Optional --> Shared[Small shared utilities, only where needed]
  Core --> Shared
  Package[Explicit profile / project declaration] --> Build[Native build and export closure]
  Build --> Core
  Build --> Optional
  External[External Lua/Rust libraries] --> Facade
```

Direction from optional modules to core means optional capability code may use
core contracts; core must not call capability-specific implementations. Host
composition should own initialization order and safe points. Proposed state is
small and context-owned. Do not promise multiple windows/audio devices,
cross-thread access or independent backends unless the actual backend supports
them. The drawing path, process inspection and resource references need a
defined safe point before any state is moved.

## Process state and lifecycle options

The MOD0 prototype storage alternatives remain open. The production candidate
uses the implementation described under MOD1 below; the benchmark report
measures actual CMake Release targets and must not be read as a projection of
the prototype layouts.

| Option | Sketch | Benefits | Costs and risks |
| --- | --- | --- | --- |
| Embedded optional fields | `struct Process { core; MvGraphic graphic; ...; }` | Fast direct access; current behavior simplest | Every process pays for every field; scheduler object still contains capability references. |
| Fixed sidecar | `struct Process { CoreProcess core; GameState game; }` | One clear facade boundary; standard actor stays simple | Every process still pays for fixed game state; moving state risks ABI/internal assumptions. |
| Lazy keyed sidecar | `VisualState *visual = state_get(ctx, id);` | Process-only workers allocate no visual state; sparse games can save payload | Lookup/table overhead; must handle stale identities, deletion, iteration and stable references. |
| Internal typed slots | `slot_get(ctx, id, MV_SLOT_VISUAL)` | Typed access and a common lifecycle path | General mechanism complexity and registration/error behavior; premature abstraction if only a few states exist. Defer. |
| Transform kept shared | `process.x`, `process.y` remain common | Flat Lua and familiar actor APIs; low migration friction | Not sufficient to separate all spatial/game dependencies; ownership and default semantics still need clarity. |

First compare a fixed small sidecar with lazy keyed storage in a disposable
prototype. Dense arrays can make lookup and iteration cheap, but allocation is
proportional to process capacity and may grow in chunks. Lazy maps allocate
only for users but add key lookup, metadata and possible fragmentation; iteration
over all capabilities needs either a separate list or scanning. Neither result
is inferable from the 464-byte record alone. Measure bytes/process, allocation
count, spawn/kill cost, iteration time and scheduler time under sparse and dense
workloads. Process identity must include runtime/context identity, not only a
reusable numeric ID; use current stale-handle rules and do not expose sidecar
pointers as stable public handles.

Illustrative internal sketch only:

```c
/* Pseudocode, not a public API. The context owns module data. */
typedef struct VisualState { double x, y; MvGraphic graphic; } VisualState;
VisualState *visual = visual_state_get(ctx, process_ref); /* keyed by full ref */
```

The process-only case should not allocate visual/collider state. A standard
actor facade can still provide flat Lua `self.x`, `self.y`, `self.graph` and
`self.collider` properties, and idiomatic Rust process access. Those are
compatibility goals for any later approved change, not APIs promised by this
proposal.

Initialization should be transactional: resolve dependencies, initialize in
topological order, and if an initializer fails, release only successfully
initialized state in reverse order. Shutdown should stop new work, reach an
owner-thread safe point, terminate processes and release their owned resources
exactly once, release module/context state in reverse dependency order, then
tear down platform services. A process killed during a tick must not leave draw
commands, registry references or retained resource references pointing to freed
state. Render snapshots may retain a resource only for the documented frame
lifetime. Keep existing process identity, stale-handle behavior, spawn options,
attached/detached genealogy and signal semantics unchanged unless a separate
contract change is explicitly approved. Do not create a second process registry.

Current ordering is visible in the hosts and native tick. Lua `tick()` samples
input when a window exists, calls `mv_process_tick`, invalidates dead Lua
handles, services audio, advances fade and syncs process/camera views
(`bindings/lua/runtime.c:5009–5041`). Its outer loop controls clock catch-up,
frame drawing and wait (`runtime.c`, runner loop; see
[runner timing](../../api/runner-timing.md)). The C scheduler sorts by priority,
skips killed and non-running processes, and stops dispatch on a process error.
It retires handles and releases queued messages, animation, graphics and draw
commands before each process destructor; it releases generic owner references
and owned text after the destructor. It then compacts live processes and
advances eligible animations, including updates to the sampled collision
shape (`src/core/process.c:2110–2204`). Neither sleep nor freeze executes the
process; frozen visuals still draw, while sleeping visuals are omitted. Rust's
managed runner samples input before each simulation tick,
services audio and renders afterward (`bindings/rust/malvado/src/runner.rs:44–63`);
manual `Game::tick()` and a `Window::frame()` are separate, and the frame guard
ends drawing on drop (`window.rs:83–126`). Returned Rust process errors and
panics become process failure at the adapter (`task.rs`); the host propagates
tick errors. The headless platform supplies no-op window/audio services
(`src/platform/headless.c`).

These are current contracts to preserve, not a proposed reordering. Existing
safe points are end-of-tick native cleanup and owner-thread host boundaries.
Future module hooks should run at those boundaries: init before host execution;
state changes from outside the game (for example, editor writes) only outside
an active native tick; process-owned state retirement at the existing cleanup
point, and module shutdown before backend teardown. Calls from a running
process must still work during its own step. Future physics
must specify whether it steps before or after process callbacks and animation;
no order is selected here. Pause, live editing, manual stepping and headless
service behavior need explicit parity tests before extending the hook contract.
In the current Lua runner an immediate startup tick precedes the timed loop,
headless runs step directly, and paused time is excluded from the accumulator.
Both managed hosts allow zero-tick frames or multiple ticks in a frame; Lua
services audio within `tick()` and Rust services it once per render iteration.
Preserve context/runtime identity, thread affinity, Lua coroutine registry
cleanup and Rust cancellation ownership.

## Three kinds of modularity and language ergonomics

1. **API/source organization:** namespaces or imports improve discoverability.
2. **Build/link selection:** native targets and transitive dependencies can
   change what is compiled and linked.
3. **Runtime availability:** a linked capability can still require per-context
   initialization and services.

One does not imply the others. `require("malvado.graphics")` cannot remove
raylib from a binary that was already linked. A Cargo feature cannot guarantee
smaller output if the CMake SDK always supplies the same archive closure.

### C

Installed CMake provides `Malvado::process`, `Malvado::process_graphics`,
`Malvado::core` and, with raylib, `Malvado::graphics`. The first two are
selective profiles, while `core` remains self-contained. Their archives
overlap: never link both selective targets with core in one executable. The
process graphics target groups graphics, animation and collision; it does not
include draw, text, cameras or raylib. There is no installed presentation
target. The separate raylib `Malvado::graphics` grouping, assets and hosts are
unchanged. Keep ABI checks and transitive target propagation accurate.
The present raylib integration groups window, drawing, input and audio in
`src/platform/raylib.c`; MOD0's measured raylib archive was about 2.44 MB and
the tested Catch! executable linked Apple graphics/window frameworks. This is
evidence for the current host only, not a proof of separate service linkability.
Installed `MalvadoConfig.cmake.in` exposes the process/core targets and optional
`Malvado::graphics`; the graphics component resolves raylib and platform
dependencies, including OpenGL/threads/X11 on relevant desktop systems,
Apple frameworks, or Android libraries. Keep service groups where their backend
requires them; do not claim independent input/audio targets without platform
build and link evidence. Raylib 6.2's `CMakeOptions.txt` exposes `USE_AUDIO`
in customized builds, and `src/CMakeLists.txt` adds `raudio.c` conditionally
on `SUPPORT_MODULE_RAUDIO`. This is a candidate for an isolated no-audio test,
not an audio-only backend. Malvado currently calls audio functions from the
same adapter as window and drawing functions; removing raylib audio would
first require an adapter seam or explicit unavailable-service behavior.

Current examples: [`examples/c/messages/main.c`](../../../examples/c/messages/main.c)
is a process-only consumer; [`examples/catch/c/main.c`](../../../examples/catch/c/main.c)
is a standard windowed game. A future target could preserve default composition
and let advanced users select components:

```cmake
find_package(Malvado CONFIG REQUIRED)
target_link_libraries(process_game PRIVATE Malvado::process)
target_link_libraries(process_graphics_game PRIVATE Malvado::process_graphics)
target_link_libraries(standard_game PRIVATE Malvado::core)
```

Use the matching context constructor: `mv_process_context_create` for process
and `mv_process_graphics_context_create` for process graphics. If one program
needs both context types, use `Malvado::core`, not a combination of overlapping
archives.

### Rust

The safe crate should remain the main entry point; evaluate its current
`default = []` and existing `assets`/`graphics` gates before adding features.
Do not silently change defaults. Cargo features are additive and unify across
the dependency graph, so mutually incompatible backend choices need explicit
compile-time errors or distinct packages rather than pretending features are
exclusive. Forward features consistently to native source builds; validate
installed SDK capabilities and ABI/version before exposing calls. Gate
capability methods and prelude exports with the same feature. Preserve typed
errors and explain unavailable capability errors; do not make safe APIs
silently disappear without useful diagnostics. Publication work (#81–83)
must account for the installed-SDK path versus source-built native code.

The current [process-only counter](../../../bindings/rust/malvado/examples/counter.rs)
uses `Game::new()`, `spawn` and manual `tick()` calls. The current [windowed
Hello game](../../../examples/rust/hello.rs) uses `Game::windowed()`, `spawn` and
the managed `run()` loop with `graphics` enabled. Keep those authoring paths.
A selective build could declare only collision (provisional):

```toml
malvado = { version = "...", default-features = false, features = ["collision"] }
```

Runnable baselines and current ergonomics are in `bindings/rust/malvado/examples/`
and [Rust process docs](../../api/rust-processes.md). `graphics` currently also
gates backend-related services; untangling this is a measured follow-up, not
assumed behavior.

### Lua

Retain `require("malvado")`, `import_globals()` and existing game entry points
as the standard facade. Investigate selective table exposure only after
registration ownership is mapped in `bindings/lua/runtime.c` and `globals.c`.
All entry points must refer to the same VM and native context/scheduler. Never
load a second VM or scheduler because a submodule was required. Specify whether
require exposes a linked capability or initializes it, and give a clear error
when a function is unavailable. External Lua and a loadable Lua module need
separate Lua ABI/version and ownership checks (see distribution's
[external Lua module](../../development/distribution.md#optional-external-lua-module)
and proposals #81–83). `require` semantics do not determine binary footprint.

Current process-only example: [`examples/c/processes/main.lua`](../../../examples/c/processes/main.lua);
current standard game entry point: [`examples/c/timing-game/main.lua`](../../../examples/c/timing-game/main.lua).
The standard require path is registered with `luaL_requiref(L, "malvado",
open_module, 0)` in `bindings/lua/runtime.c:7573` and in host setup near 7658.
`open_module` registers a broad set of process, graphics, input, audio and
asset calls in one table. `engine.context` is the native runtime context used
by those callbacks; this is one VM/context integration, not independently
loaded capability VMs. The import operation is an API table/global view, not
an independent scheduler.

```lua
-- Provisional: both imports expose capabilities linked into the same host.
local core = require("malvado.core")
local collision = require("malvado.collision")
-- The host selects the capabilities before running this script.
```

Lua process handles keep custom values in a uservalue table. `__index` checks
recognized properties first, then user values, then methods
(`runtime.c:1141–1259`); custom values can therefore shadow method names, but
not recognized engine properties. Migration must not silently turn a prior
custom name into a newly recognized built-in property. Preserve existing
method-shadowing behavior or document/version any intended collision change.
A selected composition must keep one module
registry, VM and process adapter; no separate module scheduler is acceptable.

## Distribution, export and diagnostics

Compare a standard SDK, a core-only SDK, a few selected prebuilt runtime
profiles, optional native libraries and custom builds on demand. Do not create
one binary for every feature combination. If project metadata is used, declare
capabilities explicitly and resolve their dependency closure deterministically;
Lua source scans cannot reliably discover dynamic `require` calls. The CLI
should use the declaration for `new`, `build`, `run`, `doctor` and export checks,
not become a second dependency authority for native CMake/Cargo builds.

Diagnostics should identify requested capability, whether it is built into the
SDK, initialization failure, missing transitive service, ABI/version mismatch
and platform limitation. Package verification should include dependency
closure, notices, reproducibility and offline behavior. Report separate
measures: installed SDK size, native executable size, third-party libraries,
packaged assets, build time and runtime memory. Static C linking can eliminate
unreferenced archive objects but cannot promise per-feature ABI isolation.
Desktop export packages a selected player and assets; Android uses an
architecture-specific native shared library/activity and platform packaging;
Wasm has different toolchain and browser constraints. Do not assume one
linking/export mechanism works on all three. Link the
[distribution guide](../../development/distribution.md),
[project tools](../tools/project-tools.md) and [WebAssembly proposal](../platforms/webassembly.md).

External Rust crates and Lua libraries can depend on the core or a selected
capability if public headers, safe APIs, version policy, notices and runtime
availability are stable. Standalone Rust packaging and CLI migration should
coordinate with MOD3/MOD4, but should not force all modular work into one
release or block independent incremental APIs.

## MOD1–MOD5 proposals

These are architecture milestones (not the media roadmap's M0–M4 and not
release numbers). Each needs a separate scoped implementation proposal.

### MOD1 — Scheduler/core separation

**Goal:** progressively remove game-specific ownership from scheduler
translation units while preserving process behavior and the standard language
facades. Begin with internal header seams and the smallest representative
state, not a wholesale split. A practical example is a process-only C messages
consumer alongside the existing Catch! standard game.

**Boundary/dependency:** one scheduler and existing C ABI initially; separate
core contracts from graphics/collision implementations. Keep transforms shared
only if API and ownership review supports it. Depends on MOD0's source map and
on the lifecycle contracts in `docs/api/`.

**Migration/tests:** move one family behind a compatible facade; compare API
inventory, link maps, all three language parity paths where relevant, stale
handles, spawn/kill, cleanup, failure unwind, retained drawing and resource
ownership. Run C, Lua headless, Rust installed SDK and graphical suites. Measure
per-process memory and scheduler cost before claiming benefit.

**Promotion criteria:** no duplicate registry/scheduler; unchanged documented
behavior; process-only consumer links without optional implementation objects;
standard game works unchanged; reproducible measurements show the trade-off.
**Current ownership:** The scheduler owns process lifecycle and step execution.
Draw commands are in the context-owned draw service; retained text entries are
in the context-owned text service. Draw work is completed through explicit
safe points:

```text
process step -> draw commands -> draw service -> renderer
text registration -> text service -> text draw callback -> renderer
process retirement / shutdown -> service cleanup
```

The first non-default camera selection, region, or scroll allocates one shared
view node. Later writes reuse it. Restoring all defaults (main camera, no
region, and positive zero on both scroll axes) frees it. Allocation failure
returns `MV_OUT_OF_MEMORY` and preserves the previous view. Lua validates and
prepares a detached node before native spawn, installs it without allocating
after a successful spawn, and frees it if spawn fails. A closed camera remains
selected; resolving that selection returns `MV_NOT_FOUND`. See the
[camera and view API](../../api/cameras.md#process-region-and-local-scroll).

**MOD1 evidence and remaining work:** The [scheduler and retained-draw
experiments](../research/mod1-scheduler-storage.md) describe the earlier
prototype; the [production draw benchmark](../../../tools/benchmarks/process-draw/research.md)
records actual CMake target evidence. Graphics, animation clocks, and colliders
share a lazy context-owned service. The standard context composes the services
and connects them to the scheduler at lifecycle safe points.
`c_process_only` runs a C process/messages consumer against the same scheduler
without the standard facade or services. `c_process_boundary` checks the
scheduler and context includes and, on Unix, the process-only archive members.
These checks do not add a public module API or a new installed target.

**Production memory evidence:** On macOS arm64, `sizeof(Process)` fell from
464 to 160 bytes. In the six paired draw workloads, peak tracked live usable
bytes fell by 32–54% and allocation counts rose by 5–11 calls. Default workers
allocate no per-process gameplay state. The standard context still creates one
composition block, and the draw service retains its largest table capacity
after use. See the [allocation tables and scope](../../../tools/benchmarks/process-draw/research.md#production-allocation-probe).

**Final verification boundary (macOS arm64, Apple Clang 21):** the candidate
Release `malvado_core` archive measured 94,424 bytes; private
`malvado_process_core` measured 37,200 bytes. The pinned `84502bf` Release
`malvado_core` baseline measured 84,544 bytes. These are archive file sizes,
not installed SDK, executable, or runtime memory sizes. The candidate process
archive contains version, clock, schedule, context, path, process and entropy
objects; `nm` shows its unresolved references are C runtime/system functions
and other scheduler/path objects, not camera, graphics, animation, collision,
draw or text service implementations. The C messages example and private
process-only fixture linked and ran. The standard C Catch! target linked with
raylib; its linker map and executable are recorded outside the repository in
`$TMPDIR/opencode/final-111.VVQYpv/`.

Final test record for this macOS host: C 105/105, Lua 244/244, Rust Debug and
Release plus CLI passed, and serial visual tests passed 65/65 in each build
mode. C messages/process-only smoke tests passed. These host results do not
claim Linux, Windows, Android or other platform validation. The Release link
and boundary evidence is reproducible with the commands and artifacts in the
benchmark report.

### MOD2 — Optional native modules

MOD2.1 adds two installed native profiles. `Malvado::process_graphics`
depends on `Malvado::process`. The standard facade `Malvado::core` packages
the same objects with presentation (cameras, views, draw commands and text)
in one archive for existing consumers. CMake rejects mixing the two archive
families. The selected graphics group includes a pure text alignment helper
from `graphic.c`, but no text state or rendering. Raylib's window, input and
audio still ship together through `Malvado::graphics`.

The host validates its fixed module plan before initialization and stops
started modules in reverse order on failure or shutdown. The process-only
profile installs no composition hooks and allocates no capability state.
Use this boundary for new native capabilities. For diagnostics, keep process
inspection and intrinsic counters in core. Optional diagnostics can combine
that data with metrics owned by each capability. The overlay consumes
resolved collision and graphics state; transport belongs to the host.
This does not implement diagnostics or its protocol.

The related project-tool work in #93 is a development-only follow-up. It must
not add authoring/debug overrides to exported launchers or make the host CLI a
runtime dependency. The installed CLI test relocates the SDK, but the current
debug-override work does not claim file watching, restart, or script-argument
forwarding.

The Lua run-only `--log-level` option is likewise a per-run development
override. The #93 project-tool follow-up may propose optional manifest
configuration with precedence: built-in context/backend defaults plus backend
environment, optional manifest, CLI option, then Lua runtime setter. No
manifest log-level behavior is implemented by this handoff.

See the [MOD2.1 verification record](../research/mod2-native-verification.md)
for the link, size, allocation, and platform evidence. MOD3 must define how
Rust features and Lua imports express capability availability and errors.

### MOD3 — Public modular composition

**Goal:** expose clear selective access while preserving no-boilerplate
standard games. Example: CMake component linking, Cargo `collision` feature,
and Lua selective table access each use the same underlying available
capabilities.

**Boundary/dependency:** language-specific facade over one runtime. C target
names, Rust features and Lua imports need not look identical, but availability,
errors, lifecycle and ownership must match. Depends on stable MOD1/MOD2
contracts and Rust publication/standalone packaging (#30, #81–83).

**Migration/tests:** API and migration docs, feature-unification/error tests,
Lua one-VM and import/global parity tests, Rust installed/source SDK and ABI
checks, C installed-package consumer. Standard examples must remain concise.

**Promotion criteria:** core-only and standard examples run, selected feature
does not require unrelated capability where technically separable, unavailable
features give actionable errors, SDK mismatch is detected. Open: Lua module
names and how much raylib capability splitting is real.

### MOD4 — Modular distribution

**Goal:** make selected composition reproducible from SDK through export.
Example: an explicit project capability declaration drives `doctor` and the
export's required runtime closure, without scanning Lua source.

**Boundary/dependency:** native build systems remain authoritative for C and
Rust; CLI validates declared project requirements and packages an available
profile. Depends on MOD2/MOD3 and current
[distribution](../../development/distribution.md) / [project tools](../tools/project-tools.md).

**Migration/tests:** preserve the existing default author workflow; test clean
offline and online resolution, ABI/version errors, license notices, export
contents, reproducibility and platform-specific packaging. Verify desktop,
Android and Wasm separately; record size/build-time dimensions separately.

**Promotion criteria:** declared closure equals packaged closure, missing
capabilities fail before launch with actionable diagnostics, repeated builds
are reproducible within documented toolchain limits, and no CLI requirement is
introduced to cross-compiled runtime builds. Open: number of supported prebuilt
profiles and manifest format.

### MOD5 — Extension ecosystem

**Goal:** let external Lua/Rust libraries reuse stable core or selected
capability APIs. Example: a community behavior-tree crate or Lua dialogue
library uses process handles without taking scheduler ownership.

**Boundary/dependency:** documented package/version and ownership contracts,
not a mandate for separate engine repositories. Depends on public MOD3 APIs and
distribution guarantees from MOD4.

**Migration/tests:** external consumer fixtures, supported-version and ABI
matrix, Lua VM ownership/ABI checks, Rust feature propagation and notices.
Evaluate native extension APIs only against a demonstrated use case.

**Promotion criteria:** at least one independently maintained consumer can
build against documented installed artifacts, errors identify mismatch, and
no public binary plugin ABI or dynamic unloading is required. Open: whether any
native extension interface is needed at all.

## Coordination, guardrails and priority

Coordinate with [#30 Rust ergonomics](https://github.com/jepemo/malvado/issues/30),
[#31 math and movement](https://github.com/jepemo/malvado/issues/31),
[#34–#45 capability proposals](https://github.com/jepemo/malvado/issues/34),
[#46 networking](https://github.com/jepemo/malvado/issues/46),
[#47 diagnostics](https://github.com/jepemo/malvado/issues/47), and
[#81–#83 Lua and package publishing](https://github.com/jepemo/malvado/issues/81).
These links are issue-family references; verify the individual scope before
using them as implementation dependencies. Keep this proposal aligned with
physics, graphics modes, live editing, project tools, standalone Rust
packaging and CLI migration.

**Recommendation:** establish the source/header and lifecycle seams before
adding large new native modules, especially physics or advanced graphics.
Small independent API work can continue where it does not deepen process/core
coupling. MOD0 does not block all incremental work.

`AGENTS.md` now requires scheduler code to stay independent of optional
capability implementations and routes capability state and cleanup through
context-owned services at existing safe points. MOD1 supplies evidence for
this internal guardrail. It does not create a public API, ABI, installed module
target, manifest or runtime module behavior.
