# Timing roadmap

T1 is implemented in C, Lua, and Rust. See the [T1 reference](../api/timing.md)
for executed game clocks, cooperative waits, and one-shot timers. T2–T5 below
are proposals. Promote a
proposal only with a named owner, evidence from games, bounded acceptance
tests, and a plan to maintain it across C, Lua, and Rust.

## T2: Periodic timers and clock domains

**Goal and use cases.** Give wave spawners, status effects, and resource
regeneration a fixed period even when their observer runs at a low FPS.
Compare a stopwatch helper against `now - start` before adding one.

**Prototype.** `mv.timer.create(1000, { repeat_count = -1, policy = TIMER_COALESCE })`
and `timer:consume()`; use a checked options struct and typed enums in C,
and `Duration`, typed `Clock`/`MissedIntervals` and options in Rust. Proposal:
`repeat_count` counts extra expirations after the first; `0` is one shot and
`-1` is infinite. First expiry is one period after creation. Periodic timers
reject a zero period. Queries are non-consuming; consumption acts on shared
handle state. In one tick, the first consumer in scheduler order gets the
available count; subsequent consumers see zero unless catch-up remains.

**Clock and scheduling.** Prefer phase-locked deadlines. At observation,
compute missed intervals in constant time. Compare three policies on the same
trace: `TIMER_SKIP` reports one and discards the rest; `TIMER_COALESCE`
returns one batch with the total missed count; `TIMER_CATCH_UP` returns at
most a configured count and preserves the remainder for later observations.
All three keep the original deadline phase. Count expirations against finite
repeat limits even when skipped. Explicit pause preserves phase; reset clears
pending counts and sets a new phase. Finish means no new expirations; decide
whether the last unconsumed expiry remains available. Check count and phase
overflow before any mutation.

**Ownership and domains.** Timers remain context-bound. `CLOCK_GAME` is the
default logical clock in milliseconds. `CLOCK_REAL` would use the monotonic
host clock, still queried lazily, including during debugger pause. Inject a
clock in tests; gameplay with the default domain stays deterministic in
headless mode. For `CLOCK_PROCESS`, prototype a required same-context process
handle. Count runnable logical ticks (including cadence and wait skips) but
not sleep or freeze. Reject a dead process at creation; compare invalidating
with freezing its final value on death. No callbacks or tick traversal of timers.

**Experiment and gate.** Compare a wave spawner with a loop using T1. Trace
finite and infinite repeats over 100,000 ticks with low FPS and a long stall.
Verify distinct results for the three policies, same-tick consumer order,
bounded catch-up, reset and pause, overflow, and zero regressions for T1.

## T3: Time scaling and simulation control

**Goal and use cases.** Test slow motion for combat and gameplay pause for a
menu with an interactive overlay. Gameplay pause, debugger pause, and OS
focus loss are separate states.

**Prototype.** `set_time_scale(scale)` and `time_scale()` in Lua; checked
context calls in C and `Game`/runner controls in Rust. Use a finite nonnegative
unitless scale, with a tested upper bound and minimum useful positive value.
Apply changes at the next planning boundary. Multiply elapsed wall seconds
before fixed-step planning; keep simulation ticks, FPS and logical delta
unchanged. Retain the already scaled accumulator remainder; do not rescale it.
Keep the catch-up cap. Account for dropped scaled time independently of raw
wall time in metrics. Zero issues no scheduled ticks and retains the fractional
remainder. Manual ticks and debugger single steps still execute one tick.

**Ownership and integration.** Scale belongs to the runner/context and resets
when it closes. A host or unscaled input/menu route must be able to resume a
zero-scale game. Keep input snapshots coherent across multiple steps and
check which buttons a resumed tick sees. Keep rendering and device maintenance
alive while paused. Coordinate animations, fades (#25), rendering (#34),
audio fades (#40), future physics/navigation, and editor controls before
defining any new clock domain. Explore temporal groups only if a real game
cannot implement its pause menu with one global scale and host input.

**Experiment and gate.** Replay identical commands at 0.5×, 1× and 2× and
compare state after equal executed ticks. Verify zero-scale wall input,
unscaled resume, remainder policy, overflow/catch-up logging, manual step,
and audio service continuity. Exclude rate changes and per-process delta
scaling until a separate proposal justifies them.

## T4: Scheduling and process synchronization

**Goal and use cases.** Let a dialog actor wait for an advance message and a
spawn controller wait for an encounter clear. Compare ordinary
`recv()`/`frame()`/`wait()` code first.

**Prototype.** Lua `wait_message(timeout_ms?)` and `wait_until(predicate)`;
checked C mailbox/deadline state plus explicit continuation; Rust futures
that share the current scheduler and waker. Use logical milliseconds and
T1 bounds. Evaluate predicates once per eligible activation and use existing
process error cleanup if they fail. Do not yield or recurse from predicates.
Try message-before-timeout at the same eligible activation: consume one
message on success, consume nothing on timeout. A separate peek operation
needs its own evidence. Specify a tagged result if a mailbox can hold `nil`.

**Ownership and limits.** Bind waits to the requesting process/context and
clear them on cancellation, owner cascade, failure and shutdown. Sleep or
freeze suppresses evaluation; elapsed logical time still counts towards
timeouts. No automatic wake signal. Test whether a mailbox change can mark
readiness without overriding cadence. Bound work to one predicate and one
receive per eligible poll. Document that cyclic waits without a timeout can
deadlock; no callback registry, promises or background executor.

**Experiment and gate.** Compare three real scenes against frame polling.
Replay message-before/at/after deadline traces with concurrent senders and
sleep/freeze. Verify stable priority and consumption order, termination cleanup,
drop behavior, no late waker resurrection and bounded polling on headless hosts.

## T5: Timelines and sequences

**Goal and use cases.** Check whether a reusable authored sequence pays for
itself in cutscenes, dialogue, reusable enemy scripts or synchronized tweening.
Start with ordinary sequential process code and T1 waits.

**Prototype.** Lua `timeline.play(sequence, bindings)`; checked C immutable
descriptor and playback handle; Rust typed sequence builder and a playback
handle, with awaitable completion only if T4 proves useful. Use logical
milliseconds by default. Apply events at an existing scheduler safe point
with stable timestamp/insertion order. Bound work for overdue events and
repeats. Prototype seek and skip without replaying one-shot side effects;
compare firing an explicit skip action. Cancel during normal process/context
cleanup; a finished or cancelled playback holds no target alive.

**Ownership and integration.** Separate immutable authored data from live
playback and process references. Bind targets explicitly in the same context;
ignore or error on target death according to an authored rule. Prototype
exclusive property tracks before adding blend rules; verify precedence against
process writes. Serialize authored data, not callbacks or live scheduler state.
Coordinate with [live editing](tools/live-editing.md), animation, visual effects
and audio transitions. Keep headless playback deterministic and platform
services optional. No mandatory scene, timeline or editor dependency.

**Experiment and gate.** Implement the same cutscene in two games using plain
processes and the prototype. Compare authoring steps, replay traces, allocation
counts, skipped/dead targets, conflict cases and deterministic seek/skip bounds.
Do not promote unless the timeline simplifies a real authoring workflow.
