# malvado-gui: Malvado project, asset, and process workshop

For live runtime inspection, validated edits, asset reload and scene work, see
the coordinated [live-editing roadmap](live-editing.md). These are separate
future capabilities; the GUI prototype is not an engine editor.

[DBG6 GUI integration](diagnostics.md#dbg6--gui-integration) reuses the
[DBG3 protocol](runtime-protocol.md). The CLI console works without the GUI.
The logging and counter API is in the [API guide](../../api/diagnostics.md).

Status: an unassigned future proposal. The tool is not implemented. GUI work is outside the 2.0 release gates. Reference research date: 2026-10-29. G0 is an independent prototype; the first runtime-facing work is an opt-in live inspector/workbench.

## Product proposal

Create an optional desktop app that helps users **run a game, understand its live processes, and connect external project tools**. A project remains a folder with C, Lua or Rust source, configuration, and assets. Users can edit code in any external editor and use the engine entirely through the CLI. The first useful runtime-facing tool is an opt-in inspector/workbench for a running game, not a mandatory IDE.

DIV combined programming with graphics, palettes, maps, FPG packages, fonts, and sound utilities. The [original menus](https://github.com/DIVGAMES/DIV-Games-Studio/blob/77556912335d0a1b0efea855d4eb2490cf382128/system/lenguaje.div) document that organization. Restore direct access to assets and execution, with process inspection as a specific contribution. This scope is a Malvado proposal, not a certified historical DIV replica.

## Scope comparison

| Approach | Value | Cost and limit | Proposed direction |
| --- | --- | --- | --- |
| Independent GUI prototype (G0) | Test GUI toolkit and basic tables/panels | Does not depend on runtime control | Keep independent |
| Live inspector/workbench | Inspect process tree, properties and logs; pause, step and make safe edits | Needs an opt-in runtime service and bounded commands | First runtime-facing goal |
| Full DIV-inspired IDE | Code, drawing, sound, levels, and debugger together | Large editors/tools delay the engine | Deferred |

The GUI is optional for development and is not included in exported games. It runs on Linux/Windows/macOS. Android is a game target, not an initial editor host. It must not require a project format, editor, compiler, or scene system that a code-first game does not otherwise need.

## Features by priority

| Area | First useful delivery G1 | Next G2/G3 | Later, based on use |
| --- | --- | --- | --- |
| Projects | Open folder and launch via CLI; open an external editor | Project validation and recovery | Project templates and guided setup |
| Code | External editor; go to file/line from error | Local API reference and examples | Integrated editor only if a real use case supports it |
| Execution | Attach to a running game; capture console and traceback | Pause/Resume/one-tick Step and validated reconciliation/edit requests | Optional launch/stop control after attach works reliably; embedded preview and language code reload remain deferred |
| Processes | Read-only process tree, properties and logs from the attached session | Safe edits and explicit reconciliation with runtime readback | Opt-in custom fields when metadata exists |
| Assets | Read-only inventory and selected preview | Explicit safe reload of supported assets | Asset editing after format-specific workflow evidence |
| Authoring | Keep source, assets and project files external | JSON scene editing only as a distinct explicit save/apply workflow | General scene editor and reusable authoring systems |
| Export | Desktop targets, SDK diagnostics, progress, cancel, open result | Android after CLI exporter validation | Advanced distribution profiles |
| Examples | Open a copy of starter/asteroids and controls | signals, timing, sprites, android-touch | Expanded gallery |

Runtime values are not automatically saved. Inspector edits are explicit, validated commands and are transient unless the user deliberately saves structured authored data. Scene-file editing and live simulation edits are separate modes with visible save/apply actions. No edit silently changes project files.

The first work excludes embedded game execution, a general authoring suite, visual node language, complete pixel-art editor, audio composer, line breakpoints, arbitrary Lua execution console, and full DIV environment emulation. Artists can use Aseprite or another sprite editor and Tiled for levels. The workbench adds runtime inspection and safe integration, not replacement authoring tools.

## Initial layout

One responsive window: connect/attach status in the top bar; left process tree; center selected-process properties; bottom logs and runtime status. Attach to an already-running game in a separate process before offering GUI-managed launch. G1 is read-only. Add pause/resume, exact one-tick stepping and safe edits/reconciliation in G2 through the runtime service. The UI must remain responsive if the game is slow, paused, stuck or exits. Asset preview and project/export panels can be separate later consumers. Do not promise an embedded game stream.

G0 can use fixed panels and dividers. Add single-window docking if the prototype validates it. Detached OS windows are outside the first scope. Store layout and recent projects as local preferences outside game assets. Keyboard controls, focus, DPI, UTF-8 text, and paths with spaces are acceptance criteria.

## Dear ImGui?

**Provisional recommendation: Dear ImGui for the asset and process workshop**, behind an adapter, after a prototype, with C++ limited to the tool executable. Its development-tool focus suits inspectors and data that changes each tick. It does not itself provide the project model, undo, files, or debugging. The project notes accessibility and text composition/internationalization limits that the prototype must assess. [Source: Dear ImGui](https://github.com/ocornut/imgui).

| Option | Language and dependencies | Suitability | Decision |
| --- | --- | --- | --- |
| Dear ImGui + cimgui + raylib adapter | C interface; ImGui and wrapper compile as C++ | Good candidate for inspector and multiple panels; integrate three compatible revisions | Recommended prototype |
| Dear ImGui with small C++ UI layer and custom C ABI | C++ UI/adapter; C services/core | Avoids expanding cimgui API but adds custom C++ code | Integration alternative if maintenance is simpler |
| raygui | C, integrated with raylib | Good launcher/forms candidate; assess cost of tables, trees, and complex panels | Alternative if strict C is a priority |

[cimgui](https://github.com/cimgui/cimgui) is a C API wrapper over Dear ImGui. It **does not remove C++ from the build**. It does not require changing engine Lua. Pin generated files so users do not generate bindings on every build.

[rlImGui](https://github.com/raylib-extras/rlImGui/blob/main/README.md) integrates raylib and Dear ImGui, offers a C-usable interface, and uses C++ internally. C widgets need a wrapper such as cimgui. This combination is a candidate, not proven compatibility. Pin raylib, ImGui, cimgui, and rlImGui together, including build options.

[raygui](https://github.com/raysan5/raygui) provides immediate-mode C controls for tools. It is the most direct alternative if the GUI must avoid all C++. Do not assume it automatically matches a docking panel system or build a universal widget abstraction before it is needed.

The [official docking documentation](https://github.com/ocornut/imgui/wiki/Docking) explains how to enable it for the relevant revision. Check the exact branch/revision during implementation. Do not assume every backend supports docking and multi-viewport. GUI graphics dependencies do not link into runtime/CLI or Android exports.

## Architecture shared with CLI

Create C services for project/configuration, validation, assets, jobs, and exporters. CLI and GUI consume these services. Build rules, templates, and packaging logic do not belong in a button. Keep `malvado.toml`, lockfile, and metadata as a common contract. Do not create a GUI-only binary project format. See [assets and FPG](../assets/asset-formats.md).

Prefer external authoring tools and formats where they fit; do not make them
runtime dependencies. See [external tool integration](external-tool-integration.md),
[timelines](../gameplay/timelines.md) for authored sequences, and the
[capability/profile proposal](../architecture/modular-architecture.md) for the
distinction between built, activated and imported services. Process inspection
and timing reuse the [runtime protocol](runtime-protocol.md) and
[diagnostics](diagnostics.md); they do not create a GUI-only runtime path.

Proposed layout:

```mermaid
flowchart TD
    GUI[malvado-gui: UI and preferences] --> Services[C project, asset, and export services]
    CLI[malvado-cli] --> Services
    GUI --> Debug[Local diagnostic client]
    Debug --> Runner[Runner in separate process]
    Runner --> Core[C core, raylib, and Lua]
```

The game remains a separate process. G1 attaches to an existing runtime session and reads copied snapshots, logs and process state. Add a GUI-launched child only after attach/disconnect/reconnect behavior is sound. The editor remains responsive if the game fails or does not yield. G2 adds owner-thread commands and reconciliation with acknowledgements. Capture structured errors; do not rely only on text parsing. Embedded execution is deferred and would need to solve image transfer, focus, latency and isolation.

Export jobs run without blocking the UI, with progress events and cooperative cancellation. Tool commands use structured arguments, as in the CLI. If services lack a stable ABI, an initial bridge can invoke the CLI and consume structured output. Do not duplicate logic or treat localized messages as a protocol.

## G2 process instrumentation

In core P2, prepare snapshots and commands executed **between ticks**, without an ImGui dependency. Implement the channel when runner/CLI are available. Investigate a versioned, local, opt-in channel, such as a session-specific pipe or local socket, with no default network listener; transport and command schema remain proposals. Check version and capabilities on connection; close the channel on exit. Exported release mode does not enable diagnostics by default.

Immutable snapshot: tick, PID/generation, type, parent, state, transform, next activation, and aggregate metrics. Measure a Lua resume and a tick separately; do not present them as a Lua instruction profiler. Count messages without copying payloads. Do not serialize the whole VM or run game getters/metamethods to display fields.

### Process snapshot contract

Capture a snapshot on the runtime owner thread between ticks. Give it a runtime session identifier and tick number. A session identifier uses 128 random bits and a process-local sequence. An accidental collision after restart is extremely unlikely. A runtime does not start if the operating system random source is unavailable. A process key is the session identifier and its native process identity. A retained key must never select a different process after restart. The C `mv_context_runtime_id` function and Lua snapshot expose this identity.

Copy live process records in creation order. Each record includes its key, creator key, current owner key, type, priority, state, and message count. Use an absent owner for an independent process. Include sleeping and frozen processes. Exclude logically dead processes from this list. Copy only engine fields; do not invoke Lua callbacks or retain Lua game fields, coroutines, or resources.

Copy a second creation-lineage list in creation order. Each node has a process key, creator key, and live flag. Include dead nodes only while they connect a live descendant to its creator. A dead node has no game fields or resource references. Remove it when it no longer connects a live descendant. Do not keep extra history for the inspector.

Build the ownership tree from live records and their owner keys. Build the creation tree from the lineage list. Show live records with no owner as independent processes. Show dead lineage nodes as historical ancestors. A snapshot is an immutable copy, not a subscription. A selection can become stale after capture; commands must revalidate its session and process key.

Capture both lists as one operation at a safe point. If allocation or capture fails, return an error without publishing a partial snapshot. A bounded buffer API must report the required sizes and let the caller retry. The caller owns its buffers. A snapshot does not keep processes or historical nodes alive. The C `mv_process_inspection_capture` and Lua snapshot capture the session, scheduler tick, and both lists together. An owned C process handle can keep a termination reason, but it does not keep the process or its lineage in the snapshot.

Pause stops ticks, not UI/control input. Step advances exactly one logical tick and publishes the result; it is not Lua Step Into. Rendering may present the last state with a documented audio policy. Identify snapshots and commands by session/tick, detect reused PIDs, and refresh selection when a process dies. Do not access `lua_State` from the UI thread or let the inspector modify C structures during a tick.

## Milestones and acceptance

| GUI milestone | Dependencies | Delivery and exit gate |
| --- | --- | --- |
| G0 / technical prototype | No runtime protocol dependency | Compare candidate UI stacks with tables/tree, text, DPI/focus and macOS/Linux build; choose and pin a toolkit only after evidence. Validate Windows before distribution. |
| G1 / GUI 0.1.0 | Core/CLI and G0 | Attach to an already-running separate game process; show copied process tree/properties/logs and disconnect/stale state; retain an external editor workflow. |
| G2 / GUI 0.2.0 | G1, instrumented runtime and validated protocol | Pause/resume, exact one-tick step and validated transient edits/reconciliation; report accepted/completed results and remain responsive during game failure or no-yield. |
| G3 / GUI 0.3.0 | G2 and validated asset pipeline | Explicitly reload supported assets; add metadata editing only with save/undo contracts. |
| G4 / GUI 1.0.0 | Stable project/CLI services and declared host support | Add only demonstrated project and export workflows; Android remains the game's existing export target. |

The GUI has its own version because it is optional. Its maturity must not imply runtime 2.0 maturity. Add diagnostic hooks independently. GUI delivery does not block engine/CLI stabilization. No dates are committed and no GUI phases are delivered.

### Historical GUI gates retained for continuity

The earlier proposal had these gates and acceptance targets:

| ID | Historical gate and target |
| --- | --- |
| G0 | Core alpha.3 and basic assets; compare a table/tree and PNG/atlas preview, DPI, focus, and macOS/Linux builds; validate Windows before distribution. |
| G1 | Core/CLI alpha.4 and G0; create starter, open external editor, run/restart, jump from error to file/line, preview assets and desktop export with the same project artifact as CLI. |
| G2 | G1, instrumented core P2 and validated protocol; inspect process tree/state, pause and exact one-tick step, remain responsive on game error/no-yield. |
| G3 | G2 and validated asset pipeline; edit points/pivots/animations with undo/redo and save/reopen; import FPG only after reader fixtures exist. |
| G4 | Stable project flow and declared support; create/play/inspect/export on supported hosts; Android uses the existing exporter. |

These are historical gates, not the current sequencing decision. The
attach-first G1/G2 work above replaces the old G1/G2 acceptance description;
do not silently restore the earlier launch-first behavior. G0, G3 and G4 remain
historical context and are not newly approved gates.

### Behavior-only widgets

Process properties and runtime controls are the initial workbench. A reusable
gameplay widget/form system is a separate proposal, not implied by the inspector
or process property metadata. Defer it until a real game case demonstrates a
need and the scope defines behavior ownership, input/focus, lifecycle, styling
and C/Lua/Rust access. Do not make a UI widget layer a runtime dependency.


## Future runtime consumers

The [effects proposal](../graphics/visual-effects.md) plans parameter inspection,
shader diagnostics and eventual reload. The [spatial proposal](../gameplay/spatial-attachments.md)
plans point/frame authoring, target selection, offset previews and world-transform
inspection, later including model nodes/bones. Runtime contracts precede these
editor capabilities. No editor framework is a prerequisite for their first runtime
milestones. Apply the [reevaluation rule](../README.md#promotion-into-a-release).


## malvado-gui live workflow extension

The editor is called malvado-gui for now. Existing identifiers and G0 prototype
targets keep that name. The [live editing proposal](live-editing.md) is the
source for E1–E7: built-in property editing, asset reload, flat JSON scenes,
reconciliation, selective Lua restart, custom property descriptors and optional
advanced Rust reload. These future units extend the runtime workbench without
assigning GUI or engine versions. Live editing E0 remains independent of runtime
services. E3–E6
are not a requirement for the first inspector.

A later live scene editor can stop at properties/assets/flat scenes and
reconciliation. Runtime-authored values, scene-authored values and editor state
have separate authorities. No ECS, replacement ownership hierarchy, embedded
preview, prefabs or dynamic-library reload is required. Reuse safe-point and
session-identity contracts; language-specific code reload is independent of
common property editing. See the [runtime protocol](runtime-protocol.md) and
[scenes and prefabs](../assets/scenes-and-prefabs.md) proposals for their
separate lifecycle and validation boundaries.
