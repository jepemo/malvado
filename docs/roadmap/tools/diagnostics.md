# Runtime diagnostics roadmap

This is the canonical order. The maintainer prioritized visual debugging and the
runtime protocol before detailed profiling in the review of
[#120](https://github.com/jepemo/malvado/pull/120). This follows the sequence
proposed in [#98](https://github.com/jepemo/malvado/issues/98) and supersedes
the future phase numbering in [#47](https://github.com/jepemo/malvado/issues/47).
DBG2–DBG6 are proposals with no assigned release versions.

| Phase | Workstream |
| --- | --- |
| DBG1 | Logging and runtime statistics (delivered) |
| DBG2 | Visual debug overlay |
| DBG3 | Runtime diagnostics protocol and CLI console |
| DBG4 | Performance profiling |
| DBG5 | Resource diagnostics and tracing |
| DBG6 | GUI integration |

### DBG1 — logging and runtime statistics

See the [diagnostics API guide](../../api/diagnostics.md) for logging and copied
counters in C, Lua and Rust.

The run-only Lua CLI log-level option is delivered and documented in the
[CLI reference](../../development/cli.md). It initializes the Lua context and
the managed backend before game execution; it does not persist in exports.
Future project configuration remains separate. For the proposed #93 precedence,
start with built-in context/backend defaults and the backend environment, then
an optional manifest value, then the CLI option, then a Lua runtime setter.
This is a handoff proposal, not current manifest behavior.

### DBG2 — visual debug overlay

**Current evidence (December 2026):** The Lua managed runner and C/Rust APIs
provide the initial debug layers. Managed Lua graphical preparation supports
up to 64 distinct process-retained worlds in draw order; the first process
referring to a shared world supplies its projection. The synchronous C/Rust
world draw examines at most 4096 obstacles in internal left-edge order. The
`examples/collision_debugger` runnable
smoke is Lua-only; aligned C and Rust examples are not available. The managed
CLI's `--debug`, exact `--debug=...` selection and `--no-debug` options are
covered by its installed-SDK integration test, including precedence over
declarative startup settings. The CLI does not support passing script arguments
after a project path, so script-argument forwarding is not verified. File
watching and automatic restart are not implemented. The
[render benchmark](../../../tools/benchmarks/README.md) measures the HUD and
geometry layers separately in synthetic scenes. It does not establish their
cost in a game.

The remaining #98 work is verification and example coverage, not a claim that
all language variants or editor workflow are delivered. The related #93 project
tool follow-up is dev-only; it is not an export/runtime feature.

[#98](https://github.com/jepemo/malvado/issues/98) defines the proposed
`set_debug` and `debug_config` API, CLI options and initial layer set: FPS,
runtime stats, colliders, world obstacles, bounds, pivots and process IDs.
Use the existing renderer and DBG1 statistics. Keep configuration scoped to
the runtime and off by default. Keep manifest support optional until the shared
manifest contract is available, and keep development settings out of exports.

- **Goal/use:** Show where runtime objects actually are and how the engine sees
  them, without changing simulation or collisions.
- **Provisional API direction:** Explicit read-only overlay toggles and a
  backend-neutral copied visual description for process bounds/collider
  geometry, cameras/viewports/clips, and visible-state causes. Draw overlays in
  a separate diagnostic pass; never mutate game objects.
- **Languages:** Core C supplies geometry and camera state. Lua and Rust provide
  opt-in controls or inspectors over the same authoritative data; avoid a
  second collision or camera implementation.
- **Dependencies/ownership:** Existing geometry, collision and camera contracts;
  copied snapshots; render safe points; platform-independent data with optional
  graphics presentation.
- **Accuracy/limits:** Include transformed collider geometry, camera projection
  and clipping, and actual visible/hidden state (sleeping, frozen, culled or
  otherwise suppressed where known). Label unknown visibility causes rather
  than infer them. Must not report intended geometry as actual geometry.
- **Performance/platform:** Disabled by default. Bound copied shape counts and
  draw cost. Headless tests validate geometry/state only; rendered checks need
  each claimed backend.
- **Privacy/open decisions:** Decide which internal visibility causes are
  stable enough to expose. Overlay data must omit arbitrary Lua fields.
- **Experiment/acceptance:** Create fixtures with rotated/scaled shapes,
  multiple cameras, clipping, sleeping/frozen processes and invisible objects.
  Assert copied geometry matches collision math, overlays do not change
  snapshots or hit results, counts are bounded, and image checks cover the
  rendered overlay.

### DBG3 — runtime diagnostics protocol and CLI console

The [local runtime protocol](runtime-protocol.md) proposal owns the shared wire
contract. The CLI console is the first client and works without a GUI. Start
with read-only logs, heartbeat, state and copied snapshots. Add separately
permission-gated controls only after the read-only path is verified.

- **Protocol and safety:** Opt in per run. Negotiate version and capabilities,
  authenticate local peers where supported, and reject stale session/process
  keys. No default network listener or remote evaluation. Bound clients,
  message sizes and queues; slow clients must not block a game tick.
- **Ownership:** The runner collects copies and executes validated commands on
  its owner thread at safe points, including while paused. C, Lua and Rust use
  the same capabilities and counters. The protocol is a consumer, not a
  prerequisite for in-process measurement.
- **Experiment/acceptance:** Verify opt-in, read-only permissions, malformed or
  oversized messages, stale keys, slow clients, paused commands, reconnect and
  shutdown. Verify that unsupported platforms report transport unavailability.

### DBG4 — performance profiling

For a selected process type and PID/generation, measure completed and in-flight
wall time, optional CPU time when the host can measure it, and phase data for
first activation, regular activation, cleanup and error. Show count, last,
mean and maximum duration with bounded history. A snapshot should include its
tick, runtime session, source identity where known, age and stale state. Keep
per-process detail bounded; aggregate by type for larger populations.

- **Goal/use:** Find expensive activations and understand tick cost without
  confusing cadence, idle time, or paused time with execution.
- **Provisional API direction:** Opt-in profiler configuration and copied
  snapshots with bounded aggregates by process type plus a small selected
  process view. Include count, last, mean, maximum, completed/in-flight state,
  phase, tick and runtime identity. Profiling is disabled by default; disabled
  mode should not take timestamps or allocate.
- **Languages:** C owns instrumentation and copied records. Lua and Rust should
  read the same snapshot with idiomatic types; optional scoped handles may
  select a process. Do not copy timing policy into bindings.
- **Dependencies/ownership:** Stable runtime identity and process lifetime;
  phase definitions; owner-thread snapshot APIs; safe-point collection; bounded
  storage not retained by process handles.
- **Accuracy/limits:** Distinguish wall and CPU time, first activation, regular
  activation, cleanup/error and runner phases. Wall time includes waits. CPU
  time is optional and platform-dependent. Cadence checks are not execution.
- **Performance/platform:** Measure timestamp and aggregation overhead on each
  supported platform. Define a numeric overhead budget before enabling any
  instrumentation, and verify disabled mode is effectively free.
- **Privacy/open decisions:** Decide whether source locations or labels are
  opt-in; do not capture game fields. Decide selected-process retention and
  whether CPU clocks are exposed where resolution is poor.
- **Experiment/acceptance:** Compare profiling off/on under a repeatable process
  workload. Inject slow callbacks and cadence gaps. Verify identity survives
  snapshot transport, dead processes do not become live, aggregates stay within
  fixed bounds, phases and units are correct, and overhead meets a published
  measured budget.

### DBG5 — resource diagnostics and tracing

- **Goal/use:** Explain which resource families are live and identify growth,
  without keeping resources alive or exposing private game data.
- **Provisional API direction:** Copied inventories grouped by resource type,
  with stable session-scoped identity, owner/process identity where safe,
  lifetime/state and bounded optional event rings. Report ring capacity, drops,
  and staleness explicitly. Inventory and history are separate opt-in choices.
- **Languages:** C core/platform services provide copied records; Lua/Rust
  expose typed read-only views. Keep backend-specific details optional.
- **Dependencies/ownership:** Resource ownership contracts, cleanup safe points,
  runtime/process identities, and adapter availability bits. Snapshots must not
  retain resource handles or trigger destructors.
- **Accuracy/limits:** Exact current inventory is preferable to inferred
  allocation logs. Rings may drop records; report drop counts and sequence gaps.
  Redact paths and game-provided labels by default or use explicit redaction.
- **Performance/platform:** Bounded allocation-free capture where possible;
  fixed ring sizes and sampling limits. Platform services may report only their
  own allocations. Headless must report unavailable scopes, not fake zeros.
- **Privacy/open decisions:** Choose default path/label redaction, identity
  stability, ring sizes and whether history is enabled per run.
- **Experiment/acceptance:** Exercise load/share/transfer/release and process
  cleanup across resource families. Verify exact live counts, no extra retain,
  no use-after-free, bounded memory, visible drop counts on overflow, and
  redaction in exported records.

### DBG6 — GUI integration

- **Goal/use:** Let a local editor observe diagnostics and request explicitly
  permitted controls while preserving the runner as the sole scheduler.
- **Provisional API direction:** Build on [GUI G2](gui.md#g2-process-instrumentation)
  and reuse the DBG3 protocol for copied snapshots and commands. Process control
  and [live editing](live-editing.md) remain separate permission-gated
  capabilities. No default network listener or remote evaluation.
- **Languages:** Runner/core define identity and safe-point command execution;
  C/Lua/Rust runtimes expose only shared capabilities. GUI is a client, not a
  second engine path.
- **Dependencies/ownership:** DBG3 framing and selected DBG2/DBG4/DBG5 data,
  runner ownership, GUI permissions, and bounded message
  handling. Commands execute at safe points, including a defined safe point
  while paused; they never run inside arbitrary callbacks.
- **Identity/safety:** Runtime session and process identity must prevent stale
  keys from selecting a new process. Bound key and client lifetimes, reject
  stale sessions, authenticate local peers where supported, and negotiate
  permissions/capabilities. No remote eval and no default network listener.
- **Performance/platform:** No blocking game tick on client reads. Bound queues,
  payloads and clients. Select a local transport that works on target platforms;
  unsupported platforms expose the capability as unavailable.
- **Privacy/open decisions:** Reuse DBG3 transport, peer permissions and
  redaction. Decide the GUI update rate, which capabilities the GUI requests,
  and how it reports unavailable, paused or stale data.
- **Experiment/acceptance:** Test opt-in/off behavior, permissions, malformed
  and oversized messages, stale runtime/process keys, paused safe-point
  commands, disconnect/reconnect, queue overflow and shutdown. Confirm no
  default listener, no game-thread blocking, no remote eval, and no mutation
  outside authorized safe points.

## Shared watchdog evidence (DBG3 and DBG4)

Publish an independent bounded in-flight record before each process activation
and host-loop phase. Include runtime session, process identity when applicable,
phase, monotonic start time and last completed tick. Publish a complete record
atomically or through a bounded sequence protocol; do not take a lock that game
code can hold while it runs. The watchdog may read the previous or new complete
record, never partial fields. Coordinate this record with the
[runtime protocol snapshot contract](runtime-protocol.md#snapshot-reads-fresh-capture-and-command-results).

Do not label skipped cadence checks as process execution time. Distinguish an
idle or sleeping process, loading/initialization, paused simulation, a slow
activation and a process that has not returned. Wall time and CPU time are
different measurements; CPU time may be unavailable or have coarse resolution.
Report units and sampling limits.

## Collection and warnings

Recording and heartbeat publication must be independent of waiting for the game
to reach a safe point. Use lock-safe bounded records or immutable copies. Host
stall detection must distinguish a paused runtime from one whose tick has not
returned. Publish warning thresholds as opt-in settings with rate limits and
clear thresholds; diagnostics must not print unbounded warnings or change game
behavior. When diagnostics are explicitly enabled, the default response is
warning-only: report the slow/stalled phase and continue running. Do not pause,
kill or restart a game automatically.

Do not attempt to forcibly stop an OS thread in a native callback. A watchdog
can identify and report a long or stuck activation, preserve bounded evidence,
and allow the host to request orderly shutdown or restart the isolated child
process. It cannot safely unwind arbitrary C code.

Lua instruction hooks are a possible separate diagnostic mode using
`lua_sethook` on the owner thread. Evaluate instruction-count sampling,
allocation overhead and interaction with existing debug hooks. Hooks do not
provide safe cross-thread inspection, cannot preempt a native C call, and must
not be described as a hard timeout. Define hook installation/removal for errors,
coroutine lifecycle and shutdown before using it. C and Rust callbacks are
cooperative unless instrumented internally; an external process boundary is
the safer recovery option for a truly stuck native callback.

## Evidence and acceptance

Add bounded child-process tests for a deliberately hung game, a slow callback,
a blocked native operation, a paused process, initialization/loading, cleanup,
error and repeated short processes. Verify heartbeat and published logs remain
available where possible, age becomes stale when the host stops progressing,
and no forced thread termination occurs. Compare diagnostics disabled/enabled
for overhead under a representative workload and set a documented budget
before enabling any default instrumentation.

Coordinate process phase definitions and snapshot identity with the
[runtime protocol](runtime-protocol.md) and existing core inspection contracts.
The protocol must not invent a second copy of counters. Before promoting a
proposal, identify its owner and define bounded storage and tests for C, Lua
and Rust behavior where applicable.
