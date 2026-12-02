# Local runtime protocol (MRP)

This protocol and its first client, the CLI console, are
[DBG3](diagnostics.md#dbg3--runtime-diagnostics-protocol-and-cli-console).
The protocol consumes in-process metrics. Current counters are in the
[diagnostics API guide](../../api/diagnostics.md).

Status: future proposal. **MRP** is a working name only. No transport,
wire-format, command schema or public runtime service is selected. This proposal
coordinates the diagnostic work in [#47](https://github.com/jepemo/malvado/issues/47),
the [GUI G2 instrumentation](gui.md#g2-process-instrumentation), and
[live-editing E0–E7](live-editing.md). The independently useful [G0 GUI
prototype](gui.md#milestones-and-acceptance) does not depend on MRP.

## Evidence and limits

Current runner-level pause/step and inspection hooks do not establish an
external protocol. The proposal must preserve the native process scheduler,
owner-thread access and safe-point cleanup. Crown and Bevy are primary research
comparisons for diagnostics and runtime control; they are evidence sources, not
templates to copy. A broad tool catalog can be considered later.

Coordinate external clients with [external tool integration](external-tool-integration.md),
process measurements with [diagnostics](diagnostics.md), and build/runtime/API
availability with the [modular architecture proposal](../architecture/modular-architecture.md).

## Staged scope

1. **Read-only:** negotiate session/capabilities and publish copied process
   snapshots, heartbeat, state and logs. A CLI client should be an early
   consumer, independent of the GUI.
2. **Validated mutations:** add pause/resume/step and narrow property or
   lifecycle commands. Mutations execute on the runtime owner thread and are
   validated against the current session and process identity.
3. **Reload and subscriptions:** add asset reload, scene reconciliation and
   selected definition operations only after each has an independent contract.
   Subscriptions must be bounded and support cancellation/resync.
4. **Later consumers:** expose richer DBG4 profiling and DBG5 resource data as
   they become available. DBG6 adds GUI panels on the same service. The CLI
   console and runtime do not need the GUI.

Arbitrary Lua evaluation is a distinct, later security-sensitive proposal. It
is not implied by property edits or a read-only inspector.

## Transport and client model

Compare JSON-RPC with explicit typed request/response/event messages. JSON-RPC
may simplify CLI inspection; typed messages may make bounded payloads and
capability checks clearer. Compare local IPC (such as a private pipe or Unix
socket) with loopback networking. Prefer local-only access, explicit opt-in,
session-scoped endpoint permissions and no default network listener. No final
choice is made here.

One runtime service should serve multiple clients rather than create one
independent control path per tool. Authenticate a connection to a runtime
session, negotiate protocol version and capabilities, and reject stale session
or process identities. Define permission levels for observation, control and
future reload separately. Release builds should not expose diagnostics unless
the user explicitly enables them. Bound message sizes, queue depth, retained
snapshots, subscription count and event rates; report overflow and provide a
resynchronization path.

## Snapshot reads, fresh capture and command results

Separate two operations. **Read latest** returns the last immutable snapshot
already published by the runtime; it never waits for the owner thread. **Capture
fresh** requests a new coherent capture on the owner thread at its documented
safe point, and may return pending or time out if the game does not reach that
point. It must not block protocol I/O or heartbeats. Every response includes the
snapshot session, tick, capture time/age and stale state. A stuck or paused game
must not make an inspector appear healthy just because the transport is alive.

Before each process activation and host-loop phase, publish a small bounded
diagnostic record containing runtime session, process identity when applicable,
phase, monotonic start time, and last completed tick. Publish completion and
clear/update the in-flight marker after the phase. This record supports an
independent watchdog and does not replace a coherent full snapshot. Its storage
and publication path must not use a lock that gameplay can hold while running
user code. Readers may see the previous complete record or the new complete
record, never a partial one. Keep this path bounded and safe during a stuck
activation.

Mutations are queued to the native owner thread. A response distinguishes
**accepted/queued** from **completed**, includes a request ID, and reports the
result after the operation runs at its documented safe point. Define a deadline,
cancellation behavior and a clear rule that an expired or cancelled request
cannot surprise the user by applying later. Revalidate session, process liveness
and permissions at execution time. On expiry, atomically cancel the queued
request or mark it expired so the owner thread rejects it even if the game later
recovers. A timeout does not imply that an operation completed; clients can
query its bounded request status or refresh state.

Pause stops simulation ticks but must leave control input serviceable. Step
advances exactly one logical tick and publishes the resulting snapshot. Specify
rendering of the last state while paused and whether audio continues, pauses or
fades; do not silently change either. Snapshots carry session/tick and age.
Heartbeats are independent of tick advancement and identify when the last tick
completed, allowing a paused game to differ from a stalled game.

CLI and GUI clients should distinguish at least: **paused** (the runtime reports
pause and heartbeat/control service remains active), **stalled** (heartbeat
continues but an activation/host phase has exceeded its warning threshold or
the last completed tick is old), and **disconnected** (transport/session is no
longer reachable). Unknown status is not the same as paused.

## Failure and lifecycle contract

Specify endpoint creation and opt-in, startup ordering, shutdown, disconnect,
reconnect and stale-session behavior. A client crash must not stop or corrupt a
game. A runtime crash must close endpoints and leave no stale control socket.
Backpressure must not block a tick: drop/coalesce replaceable snapshots and
logs under a bounded policy, signal loss, then allow clients to resynchronize.
Never drop a mutation silently; reject it with a specific queue-full or
unavailable error.

Errors should distinguish unsupported protocol/version, missing capability,
permission denied, invalid arguments, stale identity, unavailable runtime,
queue full, timeout/cancellation and operation failure. Negotiate optional
capabilities rather than infer them from version alone. Logs and diagnostics
must be bounded and copied; credentials or arbitrary game memory are not
included by default.

## Required tests before promotion

Test a responsive client against a running, paused and deliberately slow game;
a game stuck in a long callback; client disconnect/reconnect; runtime shutdown
and crash; stale sessions/PIDs; queue saturation; oversized messages; denied
mutations; deadline/cancel races; and heartbeat with no tick progress. Include
a bounded child test that lets a mutation expire while the game is stalled,
then releases the callback and proves the mutation does not apply after recovery.
Verify that the host remains responsive and that no timed-out command applies later.
Test multiple clients, snapshot age/resync, pause render/audio semantics, and
single-owner mutation ordering. Measure protocol overhead and demonstrate that
read-only observation cannot mutate game state. No production service or
parallel game execution is implied.
