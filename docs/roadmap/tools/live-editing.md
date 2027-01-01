# malvado-gui live editing, scenes and reload

Authored scenes and [player save data](../persistence.md) have separate lifecycles and formats.

For provisional collision inspection and query recording, see
[advanced collision C5](../advanced-collision.md#c5-spatial-acceleration-and-inspection).

See the [diagnostics roadmap](diagnostics.md) for profiling and bounded copied
inventory. Live editing can reuse the local opt-in [DBG3 protocol](runtime-protocol.md)
through [DBG6 GUI integration](diagnostics.md#dbg6--gui-integration). The DBG3
CLI console does not depend on these editing milestones.

Status: planning. E0's standalone CLI watcher, E0.1 compatible graphical
retained-window workflow, and the bounded E2 simple file-backed PNG reload
subset are implemented on this branch. E0 and E0.1 were verified with installed SDKs on
macOS, Linux/X11 under Xvfb, and a Windows runner with software OpenGL. The
Linux and Windows runs do not establish physical display or focus behavior.
This is not a runtime editing service. E1 and E3–E7 below remain future milestones.
Milestones are dependency units, not assigned releases, alphas or gates. Apply the
[roadmap reevaluation rule](../README.md#promotion-into-a-release) before
promoting each unit. The first 2.0 release gates remain unchanged.

## Current architecture and boundaries

The native core already provides context/process identities, snapshots,
properties, lifecycle operations and resource ownership. C, Lua and Rust share
that scheduler. The runner has owner-thread debug hooks, pause and tick-step
operations; these are not a general external editing service. Existing GUI
[instrumentation planning](gui.md#g2-process-instrumentation) describes
safe points and immutable snapshots. Reuse those contracts where practical.

Native image references, selected graphs, animation clocks and command lists
already have ownership contracts. They do not provide file watching or hot
replacement. Registered language process definitions are not yet a shared scene
factory registry. A JSON scene, authored identity and reconciler do not exist.
malvado-gui is the editor consumer in this proposal; the engine remains usable without it.

Keep process state authoritative in C. A property command must have the same
observable result for C, Lua and Rust processes. Bindings may translate their
idiomatic APIs and resource references; the inspector must not require a custom
implementation in every game process. Do not introduce an ECS, component model,
Godot-style node hierarchy or another scheduler for editing.

External editor and asset workflows remain separate from engine runtime
requirements; see [external tool integration](external-tool-integration.md).
The [runtime protocol](runtime-protocol.md) is the proposed shared connection
for copied snapshots and bounded commands, and
[diagnostics](diagnostics.md) describes timing/watchdog evidence. Authored
timelines are a separate gameplay proposal, not a way to schedule scene loading
or process execution: see [timelines](../gameplay/timelines.md).

## State and identity boundaries

| State or identity | Authority | Intended rule |
| --- | --- | --- |
| Runtime process state | C runtime | Current position, render selection, status and other delivered engine properties. Changes go through validated operations at safe points. |
| Scene-authored state | Scene document | Initial properties and deliberate authored overrides; runtime movement does not rewrite it. |
| malvado-gui editor state | Editor | Selection, viewport, unsaved edits, undo history and play session; not game process ownership. |
| Scene instance ID | Scene document and its scope | Stable authored string such as player_01; uniqueness and scene namespace must be validated. |
| Runtime process identity | Runtime session plus native process reference | Refers to one actual process. Restart creates a new identity; old handles remain invalid. |
| Process definition key | Registered game definition | Names a factory/type, not a suspended execution state or a runtime PID. |

Maintain an explicit association between scene instance and current runtime
process; never coerce a scene string into a native PID. Dynamic instances remain
inspectable and use ordinary lifecycle semantics. They are not automatically
saved into a scene. A terminated managed instance can have no live association;
restarting it must be an explicit policy, not accidental resurrection on every
file event. Scene membership does not create a special process parent.

## E0: independent CLI/runtime proof (#85) — implemented

E0 is a standalone CLI watcher: `malvado run --watch [PATH]` launches a separate
Lua game, checks Lua syntax before replacing a running game, and waits for later
changes after a failed validation or game exit. Locally verified with a real
headless installed SDK. It does not provide external runtime connection,
read-only inspection, property mutation, scene editing or in-place code reload.
The watcher polls/debounces files, handles Ctrl+C, and runs headless through the
ordinary Lua runner when requested. Its exact source and asset scope and
exclusions are documented in the [CLI reference](../../development/cli.md).

## E0.1: window lifetime and iteration workflow — implemented

- **Goal:** keep a useful windowed development session responsive while the CLI
  supervises fresh game generations. Compatible restarts preserve the native
  window, including its position, monitor and user-adjusted size when compatible.
  Each generation starts with fresh gameplay state. The implementation does not
  deliberately activate the window; no focus or other window-manager result is
  guaranteed by the OS.
- **Delivered workflow:** launch from the CLI, make and save a source or
  in-project asset edit, and observe a clean restart in the same native window
  for compatible desktop Lua sessions. CLI- or manifest-selected fullscreen
  and borderless modes use a full process restart, as does blocked retirement.
  A mode selected by Lua can change on the existing window. Stop from the terminal
  with Ctrl+C. Headless mode remains available for games that do not need a
  window.
- **Dependencies:** E0 process supervision and installed SDK behavior; platform
  window lifecycle and child cleanup must be verified before expanding the
  workflow. The feasibility gate below must pass before a persistent window can
  replace full restart.
- **Boundaries:** do not promise preserved game state, live mutation, an editor
  connection or a universal window manager. Stdio is not a private watcher
  control channel: the supervisor drops its startup-pipe writer, the child reads
  one gate byte, and subsequent stdin reads see EOF. Keep Ctrl+C as the explicit
  terminal exit path. No new public control surface or stdin protocol is part of
  this investigation.
- **Acceptance:** the installed macOS SDK check demonstrates repeated compatible
  save/restart with the same PID and native window ID, unchanged user geometry,
  authored resize, fresh Lua globals and texture/audio diagnostics, descendant
  cleanup, post-teardown failure, blocked and crashed host recovery,
  incompatible full restart, natural completion, and Ctrl+C cleanup. Installed
  checks also ran in Linux/X11 under Xvfb and on a Windows runner with software
  OpenGL. Those runs do not establish physical display, monitor, or focus
  behavior. X11 checks use both PID and XID because an XID can be recycled.

### Delivered graphical restart baseline

The following is a local smoke result, not cross-platform acceptance or a
persistent-window result. It used an isolated installed graphical SDK 2.6.0
built from base `8c02ddf55355915f5afa12ede162879744b7dbc7`, on an Apple M2 Pro
(arm64) with macOS 26.6.2 and the GLFW/Cocoa backend. The exact command was
`malvado run --watch --log-level debug MAIN.lua` in a temporary fixture
directory. A 420×240 window drew a rectangle every frame. Six atomic Lua edits
set x to `20 + 30 * n` and alternated red and blue. A print and flush after the
first resumed `frame()` supplied the timing marker. This measures source save to
resumed execution, not compositor presentation or pixels.

The six marker latencies were 631, 572, 612, 565, 636 and 557 ms: minimum
557 ms, median 592 ms and maximum 636 ms. CoreGraphics on-screen window IDs,
PIDs and bounds and NSWorkspace frontmost-application state were sampled about
every 20 ms. Every edit produced a new native ID and PID; the old PID was absent
at every post-edit check, and no sample contained both windows. New windows had
approximately the same startup bounds, around `(1073, 585)`. Manually moved or
resized geometry and the current monitor were not tested. Chrome stayed in the
foreground during the save samples, so this run makes no general focus claim.
Ctrl+C exited the watcher with status 0, and none of the seven game PIDs
remained. The debug log contained seven default-font loads and no graceful
texture/window shutdown message on replacements; replacement uses termination,
so this neither instrumented per-resource cleanup nor proves a leak.

A separate macOS run called `set_window_position(150, 200)` and
`set_window_size(600, 360)` only in generation 0 while both generations retained
the authored 420×240 settings. Before the edit, decorated CoreGraphics bounds
were approximately `(153, 170)` at 594×388. After replacement they settled at
`(-1490, 583)` at 420×272, confirming that the adjusted geometry was not retained
and that global desktop coordinates differed. This run did not test manual drag
or identify the monitor; Claude remained in the foreground.

The installed `check_graphical_cli_modes` check also passed on the same isolated
SDK. It covered an invalid manifest preserving the live game, corrected window
dimensions with a CLI mode override, a JSON asset-only restart and a relocated
export. A second headless macOS fixture used `os.execute` to start background
`sleep 120` in the old game's process group. It was alive before a valid edit and
absent from `ps` after replacement; Ctrl+C returned 0. This verifies that case,
not arbitrary descendants that escape the supervised group or Job.

A compact reproduction can use an out-of-project or temporary `MAIN.lua` with
Malvado 2.6.0:

```lua
local mv = require("malvado")
mv.import_globals()

local revision = 0 -- Change this on each atomic save.

local marker = process(function(self)
    local first = true
    while true do
        mv.draw.rect {
            x = 20 + 30 * revision,
            y = 40,
            width = 60,
            height = 60,
            color = revision % 2 == 0 and BLUE or RED
        }
        frame()
        if first then
            print("PRESENTED " .. revision)
            io.stdout:flush()
            first = false
        end
    end
end)

start(function()
    marker()
end, {title = "Watch E0 baseline", width = 420, height = 240})
```

The measured run substituted a numeric literal for the revision expression;
this revision variable is equivalent. A repeat with the exact documented fixture
reached `PRESENTED 0` through `PRESENTED 6`, and Ctrl+C returned watcher status 0.
Run the explicit command above, save revisions 1 through 6 atomically, and compare
save and marker timestamps. Separately sample native window identity and
foreground state, inspect replacement logs, and check descendant processes after
Ctrl+C. Treat these as manual graphical smoke steps until automated graphics
checks actually run; do not infer pixel correctness or universal focus behavior
from the marker.

A Debian bookworm Linux aarch64 baseline used base `ec0494e3`, the same
installed 2.6.0 420×240 rectangle fixture, Xvfb at 1280×900, Openbox and software
Mesa. Six atomic replacements took 395–399 ms to the post-frame marker (median
396.5 ms). Every replacement changed the owner PID. X11 recycled XID 6291463,
so an XID alone cannot prove retention. Focus moved from the xmessage probe to
each new game window. The adjusted 600×360 window at approximately `(101, 150)`
returned to 420×240 at `(431, 350)`. Ctrl+C returned 0 and all seven game PIDs
exited. This was a virtual display and window manager, not a physical Linux
focus test. The ephemeral Docker image and container were removed.

A native Windows Server 2022 x64 GitHub runner used app-local Mesa 26.3.3
llvmpipe because the default WGL lacked the required OpenGL support. Six atomic
replacements took 500–546 ms (median 500 ms), changed HWND and PID, and restored
the adjusted outer bounds `(100, 130, 600, 360)` to decorated bounds
`(294, 213, 436, 279)`. Replacement windows became foreground, but the external
focus probe could not be activated before saves, so this is not an editor-focus
assertion. Ctrl+Break returned 0 and all seven game processes exited. The Linux
and Windows cleanup probes also passed in that separate experiment CI run.
These are virtual desktop/software-renderer results, not production
retained-window results, and the experiment workflow is not part of this branch.

### Retained-window measurements

The same small graphical fixture ran through six atomic saves on each platform.
The marker follows the first resumed `frame()`. These are save-to-marker
measurements, including the watcher delay and validation, rather than timings
of compositor presentation.

| Test environment | E0 range (median) | Retained range (median) |
| --- | --- | --- |
| macOS 26.6.2 arm64, Cocoa | 557–636 ms (592 ms) | 301–366 ms (311.5 ms) |
| Debian arm64, Xvfb, Openbox and software Mesa | 395–399 ms (396.5 ms) | 322–361 ms (346.5 ms) |
| Windows Server 2022 x64 runner, Mesa llvmpipe | 500–546 ms (500 ms) | 344–375 ms (344 ms) |

All three runs kept the native window ID and owner PID. The macOS foreground
application stayed the same in the samples. Linux kept the adjusted client size
and position and the external focus probe stayed focused; the test also checked
changed pixels and a normal close followed by a save that reopened the window.
Windows kept the adjusted outer bounds and exited cleanly on Ctrl+Break. Its
external focus probe was not reliable, so that run does not verify editor focus.
See the [Windows run](https://github.com/jepemo/malvado/actions/runs/52839557776).

### Persistent-window feasibility record (#135)

This historical investigation established that safe persistence needs more than
retaining the existing native window and must not weaken E0's generation
isolation. The production companion now uses the acknowledged retirement,
containment cleanup and bounded fallback evaluated below. These source references
record the original design constraints; the CLI reference describes current
behavior.

| Source evidence | Feasibility consequence |
| --- | --- |
| [`tools/cli/src/watch.rs`](../../../tools/cli/src/watch.rs) polls every 100 ms, debounces for 200 ms, resolves the manifest and checks syntax before stopping the current game, then waits for process exit. | Validation already preserves the old generation on an edit-time syntax failure. Replacement and failure recovery must retain that ordering and the supervisor timeout. |
| [`tools/cli/src/watch_child.rs`](../../../tools/cli/src/watch_child.rs) manages Unix process groups and Windows Jobs and terminates the generation's tree on replacement. Lines 72–79 drop the supervisor's startup-pipe writer. | The current tree includes the process that owns the window. Reusing that process as a host would break per-generation teardown; retaining the window inside a killed generation cannot be safe. Dropping the writer also makes the child's later stdin reads return EOF. |
| [`src/main.c`](../../../src/main.c) lines 38–50 read one startup-gate byte; the launcher is separate from exports. | Stdin is not a private control channel: it provides only this gate and then EOF. There is no existing general control channel to reuse. Ordinary launch and export boundaries should not change for this goal. |
| [`bindings/lua/runtime.c`](../../../bindings/lua/runtime.c) creates a fresh Lua VM/context for `run_file` and cleans the context and Lua state before audio/window teardown. `start()` resolves actual settings from the manifest, Lua and CLI, then enters a blocking loop. | A normal loop can observe a request at owner-thread safe points. External code cannot safely unwind blocked initialization, game code or cleanup. Settings must be re-resolved for every generation, not inherited from stale Lua or CLI state. |
| [`src/platform/raylib.c`](../../../src/platform/raylib.c) couples `InitWindow`/`CloseWindow` with render targets, shaders, input/callback state, a static GPU cache and audio. | Retaining a window requires explicit separation of host lifetime from session resources. `CloseWindow` cannot double as per-generation resource cleanup. |

The principal blocker is descendant ownership. Standard Lua libraries can start
external processes. Closing the Lua VM does not terminate those descendants,
and the existing group/Job cleanup intentionally includes the window owner.
Arbitrary-child tracking or interception, or a rendering/process split, would
materially widen the architecture and its safety scope. Until equivalent
per-generation cleanup is demonstrated while the host remains alive, retaining
the host while terminating the generation is not an acceptable E0.1 fallback.

Use the following bounded spike gates, in order. A failed gate stops the
persistent-window path, keeps full restart as the delivered behavior and returns
the design for decision; do not continue to a later gate by relaxing the failed
criterion.

1. **Contained cleanup without renderer changes:** on Unix and Windows, use a
   non-rendering stand-in host and a generation with contained descendants,
   including descendants started through ordinary Lua facilities. Existing E0
   supervision supplies the cleanup baseline, not a required exact mechanism.
   **Pass:** after generation teardown on both platforms, the stand-in host
   remains alive with the same PID and responds to a bounded probe, while every
   contained old-generation descendant has exited. **Fail:** any descendant
   survivor, an unresponsive or changed host, cleanup that requires killing the
   host, or any required renderer change fails this gate. Do not start gate 2
   until gate 1 passes on both platforms.
2. **One compatible reload:** only after gate 1 passes, exercise one bounded,
   private request and acknowledgment at an owner-thread frame boundary after
   drawing ends. Run the old and new Lua sessions sequentially against the same
   native window. **Pass:** the native window ID is unchanged, the new session
   has a fresh Lua VM/context and no gameplay state, and no old-session GPU,
   audio, callback, input or diagnostic resource or supervised child survives.
   Compare resource counts before, between and after the two sessions. **Fail:**
   a changed native ID, stale Lua/context or gameplay state, a surviving session
   resource/child, or service at any other execution point fails this gate.
3. **Blocked-generation recovery:** separately block initialization, game code
   or cleanup so the private request cannot be acknowledged. Propose and record
   a bounded request-acknowledgment deadline, distinct from E0's existing
   process-cleanup budget. **Pass:** deadline expiry triggers full process
   restart and reaps the entire old generation, with no persistent-window
   attempt left half applied. **Fail:** a missed restart/reap, continuing to
   wait without bound, or cross-thread unwinding fails this gate. The deadline
   is a spike parameter to evaluate, not an existing runtime contract.

Only if all three gates pass should the following candidate receive further
evaluation, without committing to it:

- Retain only the native window and GL context. Release every session GPU object
  while GL is still live, stop audio after resource release and Lua finalizers,
  and reset callbacks, input edges and diagnostics. Preserve no gameplay state.
- Apply replacement only at an owner-thread safe point. Blocked initialization,
  game execution and cleanup remain subject to supervisor timeout and full
  process restart, never cross-thread Lua unwinding.
- Re-resolve settings for the new generation. Existing resize, title and state
  operations can handle compatible edits without forcing focus; incompatible
  settings require reopening the window through the safe full-restart fallback.
- After teardown, show a neutral responsive waiting state if startup fails.
  After normal close or game completion, remain idle until the next edit rather
  than reviving the game unexpectedly.
- Preserve validation-before-stop, Ctrl+C cleanup and the existing headless,
  native, ordinary and export workflows. Add no persistent state guarantee.

The separate spike recorded contained-descendant and resource-count evidence on
macOS, Linux and Windows. Production installed checks cover repeated compatible
and incompatible settings, startup failure, natural completion, normal native
close where probed, blocked and crashed recovery, and descendant cleanup. The
Linux and Windows graphical runs use virtual displays. Physical multi-monitor
behavior and Ctrl+C during every blocked phase were not measured. Do not generalize the
spike's contained-child or resource cases to descendants that escape their
process group or Job.

## Future shared development interface (optional)

An optional local CLI/GUI/MCP interface could share a bounded set of operations:
`list_processes`, `get_process`, `get_property`, `set_property`, `pause`,
`resume`, `step`, `screenshot`, and `reload_image`. This is a proposal, not an
implemented public API. Define session/process identity and stale-handle errors;
bound payloads and operation limits; version the protocol; require explicit
local opt-in; enforce owner-thread execution; and provide no arbitrary code
evaluation or remote default. Keep export/runtime distribution disabled unless
an operator deliberately enables a development build. An inspection/change
workflow should inspect a process, change its position, capture a screenshot,
then persist the intended value in source. Runtime changes are not source saves.

A small interface spike may follow E0 and E1, only after the inspection and
validated-edit contracts exist. It should test those operations and ownership
boundaries, not commit to a transport or MCP API.

## E1: live inspection and built-in property editing

- **Goal:** inspect a running game, validate process edits, pause it and step
  ticks without restart.
- **Scope:** begin read-only with process tree, logs, identity/type/status and
  common properties; add a small set of validated edits and pause/step controls
  only after read-only snapshots and session identity are reliable. Candidate properties include
  x/y/z, angle, size/scale, graph and existing selection
  fields. Explicitly distinguish writable properties from read-only identity,
  ownership and diagnostic data. Status changes use lifecycle operations.
- **Dependencies:** current snapshots, context identities, native setters and
  runner safe points. Investigate reusing the local opt-in diagnostics channel;
  transport, schema and public names remain undecided. Conceptual operations are
  list_processes, get_process, get_property and set_property.
- **Behavior:** a client first displays copied, age-marked snapshots and logs.
  For edits it sends a bounded request to the runtime owner thread. Pausing
  stops simulation ticks while control requests remain serviceable. Validate
  current session/liveness and return the accepted value or a useful error.
  Resource-valued graph edits resolve valid resources, not arbitrary pointers.
- **Acceptance:** edit position, angle, graph and scale on C/Lua/Rust actors;
  verify frozen/paused visibility and native readback, invalid/dead/foreign keys,
  readonly rejection and an unchanged process identity. Verify pause prevents
  ticks while control operations remain responsive, and step advances exactly
  the documented tick count. Measure snapshot/command
  overhead with a useful process count; do not copy entire language heaps.
- **Non-goals:** arbitrary VM evaluation, raw Rust/C field access, remote service,
  code reload or a second object model.
- **Open questions:** running-mode conflict policy, expected revision/tick checks,
  batch validation, graph loading, camera/scroll projection and audio while paused.

Prefer a simple initial conflict rule: apply edits at a documented safe point;
subsequent game writes may overwrite them. Show that result in malvado-gui rather than
silently freezing or replacing game logic. Persistent editor overrides need a
separate explicit rule. Never access Lua or process memory from a UI/watch thread.

## E2: graphical asset hot reload — bounded PNG subset implemented

The opt-in desktop Lua command `malvado run --watch=assets` reloads standalone
file-backed PNGs in place. It uses the existing private retained-host channel
and applies work on the owner thread after rendering and before the next
simulation step, including while paused. A complete candidate is decoded and
its replacement texture is staged before the current image object is updated.
The stable image-cache identity is preserved. Invalid, missing, partial and
unsupported live consumers produce diagnostics and keep the game and old image
live. A PNG rejected for consumer incompatibility does not trigger a restart.
Mixed edits and source changes use E0/E0.1's existing validated restart policy.

Whole-image graphs and retained whole-image draws follow new dimensions.
Explicit regions stay fixed if valid. Symbolic center pivots follow whole-image
resizes; numeric pivots remain fixed. Graph-derived colliders use the updated
geometry, while explicit and disabled colliders remain selected as before.
Animation graphs, atlas-backed or indexed/mutable images, and other complex
consumers are rejected. Sound, music, font, shader, data and scene files are
not live-reloaded. This does not provide E4 scene reconciliation or selective
code reload. See the [CLI reference](../../development/cli.md#command-name)
for the user-facing contract.

- **Delivered scope:** one simple resolved PNG path, a bounded private host
  notification, staged texture replacement and supported whole-image consumers.
- **Deferred scope:** atlas/animation metadata, sounds/music, fonts, shaders,
  data and scenes. These need separate validation, ownership and acceptance
  work. The initial workflow does not support them.
- **Acceptance:** installed desktop testing must cover multiple live references,
  identity/state continuation, queued drawing, changed dimensions, invalid and
  missing candidates, recovery, release, process kill and context/window
  shutdown. Keep this bounded subset separate from future broader asset work.
- **Non-goals:** process recreation, code reload, scene reconciliation or a new
  general-purpose resource framework.

Review [graph collider rules](../../api/collision.md) during implementation. Proposed
behavior: regenerate graph-derived geometry from the accepted visual, including
stable animation union bounds where applicable. Preserve explicitly overridden
colliders and collider-disabled mode. A local override may still follow the
process transform under its existing contract. Specify the exact safe point so
collision/world queries and rendered geometry do not disagree for a tick.

## E3: flat declarative scene loading and authoring

See the canonical [scenes and prefabs proposal](../assets/scenes-and-prefabs.md)
for the candidate JSON/code activation paths, identity boundaries, lifecycle,
asset validation and staged reconciliation. It includes provisional equivalent
Lua and versioned JSON room examples, a registered `Door` definition, and an
offline-save versus transient-play walkthrough.

- **Goal:** open, edit and save a small level made of ordinary process instances.
- **Scope:** a readable versioned JSON document, registered definition lookup,
  initial properties and a scene-to-runtime identity association. Initially flat.
- **Dependencies:** E1 property validation and a minimal language-neutral factory
  registration contract. C/Lua/Rust factories may require binding adapters, but
  the document and built-in property semantics must not depend on the language.
- **Behavior:** validate definitions, IDs, properties and asset references before
  activation. Instantiate through existing process APIs. malvado-gui edits authored data
  and saves deliberately; dynamic instances stay outside the document.
- **Acceptance:** load an equivalent level with definitions implemented in each
  language; report duplicate IDs, unknown definitions, bad types and missing
  assets with document locations. Save/reopen deterministically. Verify partial
  load cleanup, attached/detached descendants, termination and handle invalidation.
- **Non-goals:** prefabs, nested scenes, a new scene graph, arbitrary field
  serialization or making the scene a lifetime owner automatically.
- **Open questions:** registration keys/versioning, allowed value types, property
  defaults, activation timing, scene unload/restart scope, explicit authored
  ownership relationships and whether E6 metadata is needed for a selected game.

Illustrative schema only; graph strings require future resource resolution:

```json
{
  "name": "Level 01",
  "instances": [
    {"id": "player_01", "process": "Player", "properties": {"x": 100, "y": 200}},
    {"id": "rock_01", "process": "Rock", "properties": {"x": 300, "y": 180, "graph": "rock.png"}}
  ]
}
```

## E4: scene reconciliation

See [scenes and prefabs](../assets/scenes-and-prefabs.md) for authored IDs versus
PIDs, scene membership versus lifecycle ownership, additive load/unload, shared
assets and explicit save/apply behavior.

- **Goal:** update authored level data without resetting unrelated game state.
- **Scope:** compare the last accepted and candidate authored documents by stable
  instance ID. Preserve unchanged processes and runtime state.
- **Dependencies:** E3 and explicit lifecycle/property update policies.
- **Behavior:** new instance spawns; removed instance terminates its associated
  managed process; changed authored property updates that process. Unchanged
  authored x=100 must not reset a player that moved to x=350. A changed process
  definition is a structural/code-reload decision, not a normal property write.
- **Acceptance:** add/remove/edit an obstacle while a player keeps moving; check
  unchanged PIDs/state, descendant ownership, stale-handle rejection, failed
  validation and repeated application without duplicates. Saving must not capture
  gameplay movement unless the user explicitly applies selected runtime values.
- **Non-goals:** transparent rollback of game side effects, process-code migration,
  automatic persistence of dynamic processes or first-version undo infrastructure.
- **Open questions:** property removal/default restoration, edit/play overrides,
  user save/apply actions, dead managed instances, type replacement and undo/redo.

Validate the complete change set and stage resources where practical. Existing
spawn/kill operations do not establish a multi-process transaction. Define which
operations can roll back, whether partial commit is possible, and how malvado-gui reports
and recovers from it. Do not promise to undo I/O or destructor side effects.
Runtime-created children retain ordinary ownership: attached children may die
with their owner; detached children must not be removed merely because a scene
association changes. Define restart/unload handling to avoid duplicated survivors.

## E5: selective Lua code reload

- **Goal:** revise a process behavior while unrelated actors keep running.
- **Scope:** detect/request a script change, validate candidate definitions, update
  registration and selectively restart affected instances. Preserve scene-authored
  inputs during recreation; do not promise preservation of coroutine locals.
- **Dependencies:** definition registry, E3 identity mapping and explicit restart
  policy. E4 is useful for editor integration but not required for definition-only
  reload affecting future spawns.
- **Behavior:** a new function does not replace a suspended coroutine body.
  Prefer definition replacement plus explicit selective restart initially;
  future-instance-only replacement is a simpler alternative to evaluate.
- **Acceptance:** valid code changes affected behavior with fresh runtime handles;
  unrelated processes keep state. Syntax/registration errors keep old working
  definitions and instances. Test repeated reload and owned/detached children.
- **Non-goals:** transparent stack/local migration, arbitrary module side-effect
  rollback, Rust reload or stopping every process for a local change.
- **Open questions:** dependency tracking, dynamic instances of affected types,
  shared modules, opt-out rules, restart sequencing and candidate isolation.

Selective restart is not a simple replacement operation. Define what happens to
multiple instances of an edited definition; authored initial values versus
current runtime values; owned and detached children; public handles; queued
mailboxes/messages; referenced resources; shared modules; and side effects during
candidate loading or restart. Failures after old instances stop cannot restore
their suspended executions. Lua coroutines are suspended at scheduler yield
points; updating a function definition does not rewrite the saved coroutine
stack or its local variables. Do not describe E5 as coroutine migration.
Arbitrary stack migration is a separate research problem. Dynamic native-code
reuse also needs research into module lifetime, allocator/destructor ownership,
ABI and type-layout changes; it is not implied by E5.

Separate definition validation from registration commit and destructive restart.
Executing candidate Lua can have side effects; define a restricted registration
contract or state the rollback boundary. A failure after old instances terminate
cannot resurrect their original coroutines. Report such failures accurately and
keep the accepted definition revision and scene/runtime association consistent.

## E6: custom property descriptors

See the [property metadata proposal](../architecture/property-metadata.md) for
the optional typed descriptor, built-in authority, serialization boundary and
language-specific API constraints.

- **Goal:** inspect and edit game-specific values with little boilerplate.
- **Scope:** evaluate lightweight typed metadata with defaults, readonly/editable
  flags, validation and optional editor presentation. Start with a small type set.
- **Dependencies:** E1; promote earlier if selected scene properties need it.
- **Behavior:** a Lua definition might use defaults such as
  `process(run, {defaults={speed=2, health=100, damage=10}})`. This illustrates game
  fields, not an existing cross-language reflection guarantee. C and Rust need
  idiomatic safe registration/access mechanisms, not arbitrary memory reads.
- **Acceptance:** malvado-gui shows and edits equivalent speed/health properties in
  C/Lua/Rust; invalid writes preserve values and readonly fields reject edits.
  Distinguish defaults, authored overrides and current runtime values.
- **Non-goals:** serializing arbitrary language objects, executing getters to
  populate every snapshot or mandatory annotations on all internal game state.
- **Open questions:** supported scalars/resources, metadata lifetime, safe-point
  accessors, validation cost and explicit opt-in for non-engine state. Custom
  state may remain language-owned; its exposed editor view uses a shared contract.

## E7: Rust rebuild/restart and advanced code reload

- **Goal:** improve Rust iteration while preserving editor context safely.
- **Scope:** first evaluate compile diagnostics plus game restart with malvado-gui scene,
  selection and authored data retained. Dynamic-library reload is optional research.
- **Dependencies:** existing Rust CLI build/run and E3/E4 mappings where used.
- **Behavior:** recompilation may recreate the game session; old runtime handles
  invalidate. Map scene selections back by authored ID rather than reusing PIDs.
- **Acceptance:** compile errors leave useful diagnostics and the previous usable
  session where feasible; a successful restart restores authored scene inputs and
  editor context with a new runtime identity. Verify supported host toolchains.
- **Non-goals:** arbitrary replacement of suspended Rust futures, layout-preserving
  magic, or dynamic modules as a prerequisite for a useful malvado-gui editor.
- **Open questions:** build cost, restart scope, optional explicit state snapshots;
  for later native modules, stable C ABI, allocator/destructor ownership, live code
  pointers, module unloading, type/layout changes, panic boundaries and platforms.

Dynamic native modules or compatible definition swapping require a separate
safety proof. C code reload has similar native-code risks and is not implicitly
provided by Lua reload or language-independent property editing.

## Later research: reusable scenes and prefabs

Evaluate reusable flat groups, explicit per-instance overrides, shared definitions
and update propagation only after E3/E4 have real game evidence. Nested references
need cycle, identity, ownership, resource-path and override rules. Promotion of a
dynamic process into authored data must be an explicit user operation. Neither
capability selects a prefab schema or introduces a node hierarchy today.

## Scheduling and first useful editor

E1 and E2 can deliver independent useful development tools. E3 adds authored
levels; E4 adds incremental editing. Together these form a useful first live scene
editor without code reload. E6 can move ahead of E3 for a concrete inexpensive
property need. E5 and Rust rebuild/restart can follow independently; advanced
native reload and prefabs remain long-term research.

Keep E0–E7 as separate dependency units. Group or split them only when a human
assigns delivery scope. There is no one-phase/one-release requirement and no
additional 2.0 release gate.
All promoted work needs C/Lua/Rust behavior where applicable, lifecycle/resource
checks and relevant supported-platform automation. Later effects, shader reload
and spatial attachment inspectors consume these foundations; they do not block
basic process editing or flat scenes.

Palette asset reload and indexed-image editing are future consumers, not current
E2 behavior. See the [dynamic palettes proposal](../dynamic-palettes.md) for
format validation, last-good replacement, and palette sharing questions.
For timed sequences and authored tracks, see [the T5 proposal](../timing.md#t5-timelines-and-sequences).
