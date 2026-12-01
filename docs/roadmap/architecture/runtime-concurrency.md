# Runtime concurrency boundaries

Status: architecture proposal based on the source contracts listed below. This
is not permission to change threading, scheduler or public runtime behavior.
First identify safe boundaries for development tools and I/O; parallel process
execution remains a separate research item gated by measured workload need.

## Current source contracts

- The C scheduler is driven explicitly by `mv_process_tick(MvContext *)` in
  [`src/core/process.c`](../../../src/core/process.c) and declared in
  [`malvado.h`](../../../src/include/malvado/malvado.h). The scheduler calls
  process steps and performs lifecycle cleanup on the host's calling thread.
- [`src/core/clock.c`](../../../src/core/clock.c) converts elapsed wall time to
  bounded fixed steps and records dropped catch-up time. It does not create a
  worker or schedule rendering.
- The Lua managed loop is in [`bindings/lua/runtime.c`](../../../bindings/lua/runtime.c).
  It samples input, ticks native processes, services runner work and presents
  frames on the runner thread. Lua coroutines belong to their Lua VM; do not
  access that VM from an inspector or I/O thread.
- The Rust managed runner in
  [`bindings/rust/malvado/src/runner.rs`](../../../bindings/rust/malvado/src/runner.rs)
  advances bounded ticks, samples window input before each tick, services audio
  and renders after stepping. The Rust process adapter polls owned futures from
  the native scheduler and cancellation drops them at native cleanup points.
  The safe API uses `Rc` for managed game/window/audio state, not cross-thread
  sharing.
- Graphics frame descriptors and command data are prepared and consumed through
  the platform boundary. Resource lifetime and owner-thread rules are documented
  in the [resource ownership contract](../../api/resource-lifetime.md),
  [drawing API](../../api/drawing.md) and
  [graphics geometry](../../api/graphic-geometry.md). Platform-specific graphics/audio
  operations must follow the selected backend's thread constraints; do not infer
  thread safety from opaque handles.

These links describe current implementation entry points, not a complete
thread-safety guarantee. Re-audit them before any implementation change.

## Safe staged opportunities

Use this order. Each step needs evidence and acceptance before the next becomes
runtime work; none implies that game processes run in parallel.

1. **Observability first.** Publish bounded immutable snapshots, logs, heartbeat
   and in-flight phase records without waiting for a tick or touching language
   VMs from another thread. Test pause, stall, disconnect and stale snapshots.
2. **Independent development services.** Add only the I/O, file watch or
   decoding service needed by an actual workflow. Bound queues, report
   backpressure, and send validated results to the owner thread.
3. **Workload-justified jobs.** If profiling proves CPU-heavy pure work is a
   bottleneck, compare a bounded worker queue with the sequential path. Copy
   immutable inputs, order results explicitly, discard stale generations and
   integrate at safe points.
4. **Measured rendering.** Consider render separation only after measurements
   show that rendering itself is a bottleneck and copied snapshots/buffers can
   preserve process and resource lifetime contracts.

Do not let workers retain process pointers, Lua values, Rust references,
graphics handles or mutable runtime state. Use explicit cancellation,
generation/version checks and shutdown joins.

Before choosing even an I/O service boundary, audit Lua spawn preparation and
field synchronization, input sampling, pause/step behavior, graphics descriptor
preparation, resource ownership and the point where simulation state becomes
render data. In particular, document which thread owns Lua preparation and
input, what remains serviceable while paused, how a queued graphics command
retains its image/resource, and how moving simulation state is copied for
rendering. Do not assume that simulation and graphics already have independent
state or lifetimes.

Candidate work classes need separate handling:

| Work | Candidate execution | Integration boundary |
| --- | --- | --- |
| CPU-heavy pure work | Bounded job queue after workload measurement | Copy immutable inputs; collect results and apply in deterministic order at a safe point. Discard results for dead/stale generations. |
| Async I/O and file watch | Independent I/O service with bounded queues and debounce | Validate fully loaded candidate, then commit on the runtime owner thread. |
| Graphics upload or resource creation | Platform/backend owner thread unless the backend proves another path safe | Use backend-approved upload operation and preserve resource lifetime through queued frames. |

Measure against the same representative workload before selecting any worker
count, queue capacity or integration budget. Gates should include end-to-end
latency, throughput, memory, queue wait, integration cost, frame/tick variance,
and stale/cancelled result rates. Adopt a job path only when the measured
improvement exceeds its memory, complexity and ordering cost by an explicit
margin set for that workload. Names and defaults remain proposals. Keep
headless and single-threaded builds available. Queue saturation, cancellation,
stale results, process death and shutdown need defined behavior.

## Rendering and snapshots

Rendering separation is the last stage, not a prerequisite for service or job
work. If measurements justify it, start with copied immutable
render snapshots or buffers and interpolation between completed fixed ticks.
Render consumes a stable snapshot; it does not read live process structures or
advance gameplay. Specify resource retention until the frame completes,
snapshot age, interpolation behavior, process death, camera state and shutdown.
Keep simulation and resource ownership authoritative on the existing runtime
thread until evidence justifies a different contract. Do not make a sequential
renderer concurrent merely to match a diagram.

Platform limits are part of the design. Verify macOS backend and window rules,
Android lifecycle and graphics ownership, and WebAssembly's current
single-threaded/browser hosting constraints before any thread is enabled.
Never assume pthreads, shared memory or graphics uploads are available on every
target.

## Parallel process execution remains deferred

Parallel process steps are a difficult, separate proposal. Before testing them,
define behavior for Lua VM ownership, Rust future polling, cross-process writes,
message order, process priority, cancellation, random-number state, resource
ownership, deterministic traces, error handling and shutdown. A second executor
or alternate scheduler is not acceptable. Existing per-process sequential
behavior and safe-point cleanup remain the baseline.

Choose parallelism only after representative arcade, Mode 9 and adventure
workloads show that process execution is a measured bottleneck, not I/O, rendering,
or asset loading. Record throughput, latency, memory, contention and result-order
cost against sequential execution. Include reproducible traces and lifecycle
tests before proposing implementation. No threads, worker pool or runtime
configuration change is selected by this document.
