# Game timing

Use `mv.wait(500)` to suspend a process for half a second of simulation time.
Use `mv.timer.create(500)` when a process needs to keep running while a
countdown runs, for example to move while a weapon cools down.

## Clocks

| Lua namespace | Flat function | Result |
| --- | --- | --- |
| `mv.time.game_ms()` | `game_time_ms()` | Logical milliseconds, with fractions |
| `mv.time.ticks()` | `game_ticks()` | Executed scheduler ticks, as an integer |
| `mv.time.ms()` | `time_ms()` | Monotonic milliseconds, with fractions |
| `mv.time.seconds()` | `time_seconds()` | Monotonic seconds, with fractions |

The flat functions are also members of `mv` and are available through the
normal `import_globals()` call. Game time starts at zero during initialization.
The immediate startup tick counts as tick one. All callbacks in tick N see
tick N and logical time N × 1000 / simulation rate. The game clock requires a
live context, but no current process. Monotonic time works without a game or
device. Its origin is unspecified; use it for wall-time measurements, not
calendar dates or deterministic gameplay. A failed clock read reports an error.

Planning steps never changes the game clock. Render-only frames, discarded
catch-up time, and debugger pause do not count. A manual or debugger step
counts once. A tick entered by the scheduler counts even if a process errors.
Rejected scheduler calls do not count.

Native ticks use `uint64_t`. Lua reports an error above `math.maxinteger`.
Millisecond readings use binary64. Adjacent ticks can have the same displayed
time in a very long session; an unrepresentably large reading is an error.
The engine computes readings from ticks and the configured rate without adding
rounded milliseconds each tick.

## Wait in a process

`wait(milliseconds)`, `mv.wait` and `mv.process.wait` are the same cooperative
operation. Only the current scheduler-owned, yieldable coroutine can call it.
Setup, destructors, nested user coroutines, and non-yieldable callbacks cannot.
There is no `actor:wait` method.

The engine rounds the duration up to a whole logical tick, then resumes at the
first eligible activation at or after the deadline. `wait(0)` still yields until
the next eligible activation. Cadence continues while a runnable process waits,
with no backlog. Sleep and freeze pause cadence; neither cancels a wait, and an
expired deadline cannot wake the process. A waiting process stays running for
status and drawing. Its last drawing commands remain visible as between
`frame()` calls. Waiting alone does not pause animation.

`self.delta` still measures logical **seconds** since the last activation. It
includes skipped and inactive ticks and can be large after a wait. Do not apply
it blindly as a movement delta. Killing a process or ending its callback
normally or with an error discards its wait.

## One-shot timers

| Namespace | Flat function | Method |
| --- | --- | --- |
| `mv.timer.create(ms)` | `timer_create(ms)` | — |
| `mv.timer.elapsed(t)` | `timer_elapsed(t)` | `t:elapsed()` |
| `mv.timer.remaining(t)` | `timer_remaining(t)` | `t:remaining()` |
| `mv.timer.finished(t)` | `timer_finished(t)` | `t:finished()` |
| `mv.timer.reset(t, ms?)` | `timer_reset(t, ms?)` | `t:reset(ms?)` |
| `mv.timer.pause(t)` | `timer_pause(t)` | `t:pause()` |
| `mv.timer.resume(t)` | `timer_resume(t)` | `t:resume()` |
| `mv.timer.paused(t)` | `timer_paused(t)` | `t:paused()` |

A timer starts immediately. Zero duration is already finished. Elapsed and
remaining time are in milliseconds, clamped to the configured duration and
zero respectively. Queries do not consume progress; use `finished()` to test
expiration independently of display rounding. Reset restarts the timer and
clears pause. Omit the duration to reuse the current value. An invalid reset
leaves the timer unchanged. Pause and resume are idempotent and preserve the
elapsed time. A finished timer does not pause or restart until reset. Mutations
return no value in Lua.

Timers advance on executed ticks regardless of the creator's cadence, sleep,
freeze, or death. They have no callbacks or per-tick update pass. Lua variables
can share a timer by reference. Process defaults reject timer userdata; create
per-process timers in the body. Lua frees timers when they are no longer
referenced. Other contexts cannot access a retained timer after shutdown.

Durations must be finite nonnegative numbers. Strings and missing arguments
are errors. Lua rejects integer inputs above 2^53 milliseconds. The engine
checks the exact binary64 duration multiplied by the configured rate, rounds
up to ticks, and rejects deadlines beyond the native tick range. Pausing and
resuming stores elapsed tick spans without rounding them to milliseconds.

## C and Rust

C uses [`malvado/timing.h`](../../src/include/malvado/timing.h) with a live
context and checked result/output pairs. A native callback cannot suspend its
stack: store the next state, call `mv_process_wait(ctx, id, ms)`, then return
`MV_STEP_YIELD` on success. A done or error result discards the wait. C callers
release timers with `mv_timer_destroy`, even after context shutdown; other
operations require a live context with the original identity.

Rust provides `game_ticks()`, `game_time_ms()` and `timer(Duration)` on both
`Game` and `ProcessContext`, and `malvado::time_ms()` without a game.
Use `process.wait(Duration::from_secs(2)).await?` in the owning process. Only
one wait can be pending per process; dropping it cancels that wait. Timers are
not cloneable, but can be shared explicitly with `Rc<RefCell<Timer>>`. Timer
operations after shutdown return `Error::Closed`. Rust accepts up to 2^53
nanoseconds per duration, about 104 days. Conversion rounds up when the
requested duration is between two representable millisecond values.
