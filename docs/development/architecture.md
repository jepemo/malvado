# Engine architecture

Malvado uses one native process scheduler for C, Lua and Rust. The
[public API reference](../api/README.md) describes the contracts each
language exposes.

```mermaid
flowchart TD
    C[C game] --> Core[Standard C composition]
    Lua[Lua runner] --> Binding[Lua coroutine adapter]
    Binding --> Standard[Standard context composition]
    Rust[Rust game] --> SDK[Rust SDK]
    SDK --> Standard
    Standard --> Scheduler[One process scheduler]
    Standard --> Services[Context-owned graphics, animation, collision, draw and text services]
    Backend[raylib or headless backend] --> Services
    ProcessOnly[C process/messages consumer] --> Scheduler
```

The scheduler owns process identity, lifecycle, messaging and execution. The
standard context composes it with game services and connects them at lifecycle
safe points. Installed CMake targets `Malvado::process` and
`Malvado::process_graphics` expose selective native compositions. The latter
adds process graphics, animation and collision, and transitively depends on
`Malvado::process`. It does not include draw, text, cameras or raylib. The
standard `Malvado::core` remains self-contained; it is not linked together with
these overlapping archives in one executable. Use `Malvado::core` when an
executable needs both standard and selective context types.

## Repository layout

| Path | Responsibility |
| --- | --- |
| `src/core/` | Context, clock, process scheduling, lifecycle and shared data. |
| `src/include/malvado/` | Public C interfaces. |
| `src/platform/` | Window, drawing, input and audio implementations. |
| `bindings/lua/` | Bundled Lua integration and coroutine adapter, built by CMake. |
| `tools/cli/` | Rust authoring CLI, built by Cargo through CMake. |
| `bindings/rust/` | Safe gameplay crate and raw FFI crate, built by Cargo. |
| `examples/` | Runnable games and teaching examples. |
| `tests/` | Engine, binding and exported-player verification. |

The C core builds and runs without Lua or raylib. The public headers keep
Lua and raylib types out of the engine interface. The asset component can
parse metadata without a graphics backend. The raylib adapter provides the
graphics and audio services used by graphical games.

The [authoring CLI](authoring-cli.md) invokes the native Lua runtime from
the SDK. The gameplay bindings continue to share the C scheduler.

## Progressive disclosure and layers

Keep the first game path direct: create processes, give them behavior, and use
the standard runtime. Introduce optional capabilities and authoring layers only
when a game needs them. A game must remain code-first; no compiler, GUI, scene
format or editor is mandatory.

The process is the primary identity and unit of behavior, scheduling, lifetime,
ownership and messaging. Add properties or focused capabilities to processes
without replacing that model with an ECS, a node hierarchy or another
scheduler. Graphics, audio, physics, input, assets, diagnostics and future 2D
or 3D services may be optional modules when their boundaries and platform
support are clear. A module's presence in a build, runtime activation and
language-level import are separate facts.

Keep one native behavior and expose it through idiomatic C, Lua and Rust APIs.
Their names and syntax can differ; ownership, lifecycle and observable behavior
must be clear. Before creating a new project or asset format, editor or service,
check whether an existing tool or format meets the need. Extend or integrate it
when that is simpler than replacing it.

Design boundaries so future concurrency can be safe: use explicit ownership,
immutable snapshots and bounded work. Do not add parallel process execution or
extra runtime threads until measured workloads justify them and ordering,
resource access and shutdown are specified. Validate architecture with real
arcade, Mode 9 and adventure game designs, including lifecycle and failure
tests, rather than a framework diagram alone. These principles guide proposals;
they do not claim that optional modules or parallel execution are implemented.

See the proposals for [custom process property metadata](../roadmap/architecture/property-metadata.md),
[runtime concurrency](../roadmap/architecture/runtime-concurrency.md),
[scenes and prefabs](../roadmap/assets/scenes-and-prefabs.md),
[runtime protocol](../roadmap/tools/runtime-protocol.md) and
[diagnostics](../roadmap/tools/diagnostics.md).

## Process adapters

C hosts drive the context and keep state in callbacks. The [C process
contract](../api/c-contract.md) defines step results and cleanup. The Lua
runner drives the clock and rendering. Its adapter resumes a coroutine in
the game VM and keeps its registry reference until cleanup. See the
[Lua process guide](../api/lua-processes.md) and
[runner timing](../api/runner-timing.md).

Rust games own the context through `Game` and drive native ticks in their
host loop. Each process future owns its state. The adapter polls it when
the native scheduler activates that process. Native safe points determine
when cancellation drops the future. See [Rust processes](../api/rust-processes.md)
for wake behavior, cancellation and panic handling at the C boundary.

## Ownership and linking

`mv_process_context_create` creates a scheduler/process context.
`mv_process_graphics_context_create` creates the process graphics, animation
and collision composition. A capability-dependent `MvResult` API reports
`MV_INVALID_ARGUMENT` when its context does not provide that capability; this
does not apply to every scalar/internal operation. Contexts and their services
are owner-thread resources. Dependencies initialize before dependents; failed
initialization rolls back only completed services in reverse order. Process
state retires at scheduler safe points, and context-owned services shut down
before their backend. Build/link availability, runtime context capability and
language binding exposure are separate.

Contexts, process references and graphics services have explicit owner
threads and lifetimes. See [process cleanup](../api/process-cleanup.md)
and [resource ownership](../api/resource-lifetime.md). The Rust raw crate
checks the native ABI and SDK version before use. The safe crate wraps
that boundary. See the [Rust SDK support policy](../api/rust-support.md)
and the [installed SDK guide](../site/sdk.md).

Process retirement first removes process-owned draw, graphic, animation and
collision state through the context services. Text entries are released with
their owner process. Context shutdown then closes remaining service state
before backend teardown. Lua handles and Rust process futures still retire at
their existing native scheduler safe points. The current lifecycle evidence
and limits are recorded in the [MOD1 roadmap](../roadmap/architecture/modular-architecture.md#mod1--schedulercore-separation).

Keep behavior in the native implementation when it is shared by the three
languages. Document any difference in availability or semantics in the
[language matrix](../api/language-parity.md) and update the applicable
contracts and tests with the change.

## Verification

Use `mise run test-c` for the dependency-free core, `mise run test-headless`
for Lua without graphics and `mise run test-rust` for the installed Rust
consumer. Graphical checks and export verification are described in the
[CI guide](ci.md). Scope and acceptance history are in [versions](../versions/README.md).
