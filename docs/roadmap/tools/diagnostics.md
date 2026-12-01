# Runtime diagnostics and process timing

Status: future proposal coordinated with [#47](https://github.com/jepemo/malvado/issues/47),
[the #98 GUI proposal](https://github.com/jepemo/malvado/issues/98), and
[GUI G2](gui.md#g2-process-instrumentation). The two issue histories use
different numbered sequences. Do not select or combine them silently.

| Historical source | Numbered sequence recorded there |
| --- | --- |
| #47 | DBG2 process profiling; DBG3 visual diagnostics; DBG4 resource diagnostics; DBG5 external tool integration. |
| #98 | DBG2 visual diagnostics; DBG3 runtime protocol; DBG4 process profiling; DBG5 resource diagnostics; DBG6 GUI integration. |

Use these canonical workstream names while coordination remains open: **process
timing and profiling**, **visual debug views**, **runtime protocol integration**,
**resource diagnostics**, and **GUI integration**. They are names, not an
approved ordering or phase assignment. The existing GUI and protocol proposals
remain independently useful; this mapping does not change their scope.

The [runtime protocol](runtime-protocol.md) is a future transport consumer,
not a prerequisite for in-process measurement.

## Proposed measurements

For a selected process type and PID/generation, measure completed and in-flight
wall time, optional CPU time when the host can measure it, and phase data for
first activation, regular activation, cleanup and error. Show count, last,
mean and maximum duration with bounded history. A snapshot should include its
tick, runtime session, source identity where known, age and stale state. Keep
per-process detail bounded; aggregate by type for larger populations.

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
The protocol must not invent a second copy of counters. Before promotion,
coordinate the conflicting #47/#98 numbering against their source and choose a
maintained owner for each canonical workstream. Then define bounded storage and
tests for C, Lua and Rust behavior where applicable.
