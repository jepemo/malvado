# Runtime diagnostics

See the [project manifest reference](../development/project-manifest.md) for
project-level logging defaults and validation timing.

This guide covers logging, runtime and platform counters, and visual debug layers.
See the [diagnostics roadmap](../roadmap/tools/diagnostics.md) for future work.

## Visual debug layers

Layers are off by default. In Lua, call `mv.debug.set {colliders = true,
pivots = true}` (or the flat `mv.set_debug { ... }`) to change selected layers.
Omit keys to leave them unchanged, or set a key to `false` to disable it.
`mv.debug.config()` (or `mv.debug_config()`) returns a copy of the current
selections. Set the `debug` field in startup options to select layers before
the first frame. In Rust, use `Game::set_debug` with
a `DebugPatch` and read the selections with `Game::debug_config`. In C, use
`mv_debug_set(ctx, mask, enabled)` and `mv_debug_config(ctx, &enabled)`.

| Lua and Rust key | C flag | Shows |
| --- | --- | --- |
| `fps` | `MV_DEBUG_FPS` | The measured prior frame interval in milliseconds and its reciprocal in frames per second. It is omitted until a valid interval exists. |
| `stats` | `MV_DEBUG_STATS` | Cumulative context ticks and the live process count. Ticks per second are not currently measured. |
| `colliders` | `MV_DEBUG_COLLIDERS` | The effective collision shape, even on a sleeping process or one without a visible graphic. |
| `bounds` | `MV_DEBUG_BOUNDS` | The screen-aligned bounds of the submitted primitive or image. |
| `pivots` | `MV_DEBUG_PIVOTS` | The screen position of the submitted graphic's pivot. |
| `process_ids` | `MV_DEBUG_PROCESS_IDS` | The native numeric process ID and type, including sleeping processes. |
| `world` | `MV_DEBUG_WORLD` | Stored obstacle rectangles of a standalone collision world, as orange outlines. Drawn only by an explicit frame call that borrows the world (see below). |

Lua uses named options and does not export the native `MV_DEBUG_*` constants.
Setting Lua debug options to `true` selects the `MV_DEBUG_DEFAULT` preset for
FPS, stats, colliders and world obstacles; `false` clears all layers. In C and
Rust, `MV_DEBUG_DEFAULT` is the matching activation preset, not an additional
layer. Use named Lua keys or other native `MV_DEBUG_*` flags to select
individual layers.

Windowed Lua and Rust runners draw process geometry through the shared process
renderer. World diagnostics use the same camera, scroll, and clip as the
process geometry. The runners draw the FPS and stats HUD last, after scene
text and fades. With a virtual canvas, the HUD draws on the window after the
canvas blit and can cover the black bars. C hosts can use the same final draw
step with `mv_window_draw_debug_hud(ctx)`. Headless runs store the settings
but draw nothing.

### World obstacles

A standalone collision world is not part of the context render frame, so no
automatic pass knows it. The `world` layer therefore uses an explicit,
synchronous frame call that borrows the world for one call and retains
nothing:

```c
MvProcessRef *projection = NULL; /* or a live process to use its camera/clip */
if (mv_window_draw_world(ctx, world, projection)) {
    /* Orange obstacle outlines were drawn in the active frame. */
}
```

`mv_window_draw_world(ctx, world, projection)` requires an active frame and
`MV_DEBUG_WORLD` enabled; otherwise it returns 0 without drawing. With a
non-NULL projection it projects and clips each obstacle through that
process's camera and region like the process's own graph, and suspends and
restores the host clip/scroll scopes. With NULL it draws in current window
coordinates under the active clip and scroll scopes. The pass walks the
authoritative world storage through `mv_collision_world_visit` and stops
at most `MV_DEBUG_WORLD_OBSTACLE_CAP` (4096) obstacles, in internal left-edge
order. It does not tick, allocate, activate processes or change collision
results, and it keeps no pointer, callback or resource after it returns.

In Rust, `frame.debug_world(&game, &world, projection)` wraps this call for
an active frame guard; `projection` is an `Option<&Handle>`. It returns
whether the overlay pass ran.

The managed Lua runner also draws this layer for you: during graphical
preparation it collects each live process's raw `self.world` userdata,
deduplicating worlds by pointer. It prepares at most 64 distinct worlds in
process draw order. The first process that refers to a shared world supplies
its projection. Right after the scene pass it
calls the same native overlay synchronously, while the borrowed pointers
are still alive. No Lua code runs between collection and drawing. A process
with no `world` field, a non-world value, or a closed world is skipped
silently. Worlds that no live process retains are not drawn automatically
in Lua; write an explicit C/Rust-style frame call if you need one.

## Lua API

The flat functions are available after
`require("malvado").import_globals()`. Module calls are `mv.log`,
`mv.set_log_level`, `mv.log_level`, and `mv.debug_stats`. The `mv.debug`
namespace provides `log`, `set_log_level`, `log_level`, `stats`, `set`, and
`config`. Visual debug also has flat module and global forms:
`mv.set_debug(options)` accepts `true` for the default preset and `false` to
clear all layers; an options table applies partial changes. It does not accept
a bit mask or numeric preset value. `mv.debug_config()`
returns all seven layer names as booleans. The flat forms `set_debug(options)`
and `debug_config()` share these implementations.

Runnable examples in [`examples/diagnostics/`](../../examples/diagnostics/)
show all log levels and dynamic filters, live scheduler counters, and native
image ownership with explicit garbage collection. See the shared
[example guide](../../examples/diagnostics/README.md) for commands, expected
output, headless behavior, and asset licensing.

The [collision debugger](../../examples/collision_debugger/README.md) shows
runtime collision overlays, an explicit and an automatic collider, camera
movement, and live layer toggles. Only the Lua version is included; aligned C
and Rust examples are not part of this milestone.

```lua
local mv = require("malvado")
mv.log("info", "level started")
mv.set_log_level("warn")
assert(mv.log_level() == "warn")
local stats = mv.debug.stats()
print(stats.tick.actual, stats.processes.total)
```

```text
log(level: string, message: string) -> no values
set_log_level(level: string) -> no values
log_level() -> string
debug_stats() -> table
mv.debug.log(level: string, message: string) -> no values
mv.debug.set_log_level(level: string) -> no values
mv.debug.log_level() -> string
mv.debug.stats() -> table
```

Record levels are `trace`, `debug`, `info`, `warn`, and `error`; the threshold
also accepts `off`. Invalid types, arity, levels, or runtime operations raise
a Lua error. Strings are length-delimited. At most 4096 bytes are examined
and output is escaped ASCII on stderr. NUL, controls, newline, backslash, and
non-ASCII bytes are escaped; formatting is never interpreted. Output is best
effort, may block, and does not report write errors.

The named Lua constants are `LOG_TRACE`, `LOG_DEBUG`, `LOG_INFO`, `LOG_WARN`,
`LOG_ERROR`, and `LOG_OFF`. They are available as globals after
`import_globals()`, as fields on the `malvado` module, and as fields on
`mv.debug`. Use the first five as `log` levels and use `LOG_OFF` only as a
threshold. Context creation initializes its threshold to INFO. Read the current
threshold with `log_level()`; filtering is internal and has no separate check
function. `set_log_level` changes the context threshold and, in the managed Lua
runner, the backend threshold for that session. There is no counter reset or
separate logger initialization call. A call with no context in the C API uses
the fixed INFO threshold.
`error`/`LOG_ERROR` is only a severity. It does not terminate the game or
change control flow.

Each emitted record starts with `[malvado][LEVEL][origin]`, then includes
`[ms=...]` when a monotonic timestamp is available. Context records also include
`[ctx=...][tick=...]`, and records written during a process callback include
`[process=...]`. The message follows a space and ends with a newline. Context,
tick, and process fields are absent for a no-context call; unavailable time is
omitted. The native logger writes escaped records to stderr. Raylib backend
records use the same escaped formatter and the `[malvado][LEVEL][backend]`
origin. They go to stderr on desktop and Android Logcat with the `raylib` tag.
The context logger threshold normally applies only to context records. C and
Rust context-level setters do not change the process-global backend threshold.
The managed Lua runner is a scoped exception: an explicit `mv.set_log_level`
also sets the backend threshold for that runner's window and audio services.
This override can be set before the first window or audio open. The runner
restores the environment-selected backend threshold after it closes its window
and audio services. Headless Lua has no backend threshold to change.

For Lua projects and loose Lua scripts, `malvado run` also accepts
`--log-level LEVEL` and `--log-level=LEVEL`. The values are exact lowercase
`trace`, `debug`, `info`, `warn`, `error`, or `off`. The CLI applies the level
to the context before loading modules or running the script, and before window
or audio startup. A top-level or later game-code `set_log_level` call can
change it. The CLI level overrides the ordinary `MALVADO_LOG_LEVEL` backend
setting. With `MALVADO_LOG_LEVEL=native`, the host keeps its backend policy,
but the CLI still sets the Lua context threshold. The visual debug overlay is
independent of log filtering.

Missing, empty, invalid, or repeated `--log-level` options are command-line
errors and exit with status 2. `off` filters normal error-level records too,
but does not hide mandatory failure or fatal diagnostics. This option is
run-only; exported games do not persist or receive the CLI setting. C and Rust
setters still change only their context threshold. `MALVADO_LOG_LEVEL` remains
a backend-only setting, not a way to initialize the C or Rust context.

The raylib backend threshold is process-global and defaults to `warn`. Set
`MALVADO_LOG_LEVEL` to `trace`, `debug`, `info`, `warn`, `error`, or `off` to
select it. Values are case-insensitive. An unset or unknown value uses `warn`.
The backend reads this setting once, at the first valid SDK graphics or audio
initialization, and keeps that configuration for the process, including later
reuse. For example, set it before starting a Lua game with the CLI:

```sh
MALVADO_LOG_LEVEL=info malvado run
```

Set it in the shell before launching an exported standalone game, or before
launching a C or Rust game. On Windows, use the shell's environment syntax, for
example PowerShell: `$env:MALVADO_LOG_LEVEL = "info"; .\\game.exe`.
Verbose backend logging does not require the visual debug overlay.

Raylib owns mutable process-global callback and threshold settings. Malvado
serializes the one-time callback installation when SDK window and audio owners
start independently. Do not use raylib concurrently with the first installation.
Do not replace the callback or change raylib's native threshold while Malvado
owns them.
Direct-raylib embedders that own the callback or threshold can set
`MALVADO_LOG_LEVEL=native` before initialization. This leaves raylib log handling
to the host. A shell variable is not a supported launch control for Android APKs.
In a Lua APK, put `mv.set_log_level("debug")` before `mv.start` or before
returning the game table to see window initialization logs.

Raylib fatal records remain terminating and are not filtered by the threshold.
Raylib reports window and audio startup failures as warnings. At `error` or `off`,
the backend captures the first synchronous diagnostic at the highest severity
and emits its detail as an error if startup fails. It uses a generic error only
when raylib provided no detail. Android window initialization can report a
warning even when raylib later marks the window ready because some EGL failure
returns are ignored. Malvado preserves that startup warning as an error at strict
thresholds; it cannot determine the exact Android EGL state from raylib's result.

`debug_stats()` returns a fresh table. Integer counters saturate at Lua's
maximum integer. `runtime.id` is a 48-character hexadecimal runtime identity;
`runtime.time_ms` is monotonic milliseconds from an unspecified origin and is
valid only when `runtime.timestamp_available` is true. `tick.planned` is the
sum of logical steps returned by successful time-planning calls; it is not the
number of calls. `tick.actual` counts successful scheduler tick entries,
including explicit manual ticks. See [runner timing](runner-timing.md) for how
planned steps differ from executed ticks. `processes` contains `total`,
`running`, `sleeping`, and `frozen` current counts. `process`, when present,
contains the active callback's `id`, `parent`, `type`, and `status`. The
snapshot is taken during the call, so this field describes that callback; it is
omitted outside a process callback.

`scheduler` contains lifetime
`spawned`, `terminated`, `native_callbacks`, `planned_ticks`, and `dropped_ms`
(milliseconds). `messages.pending` and `resources.managed` are current gauges.
When available, `resources.window` has `textures` and `fonts`; `resources.audio`
has `decoded_sound_samples`, `music_streams`, and `sound_instances`. These are
shared platform adapter counts, not counts per context or external backend
allocations. `rendering.frames` counts completed SDK frame pairs for the open
window session and resets on successful reopen. `rendering.retained_commands`
is available only in the standard context. Unavailable scopes are omitted,
not represented as zero. There is no explicit counter reset. Context counters
end with context lifetime; platform gauges change with allocation/release.
All integer counters saturate at their maximum instead of wrapping. A native
callback is counted once after it returns, including callbacks that return an
error. Context scheduler counters and current process/message/resource gauges
are per context. Window and audio gauges are shared platform-service counts;
frame counts are for the open window session. There are no logical visual
counts or playing-voice counts: these APIs do not report estimates for them.
The C snapshot availability bits identify supported scopes. In Rust, optional
platform scopes are `None` when unavailable. Lua omits unavailable scopes.
Use the [resource lifetime guide](resource-lifetime.md) to understand who keeps
an image or draw command alive, and the [process guide](lua-processes.md) for
sleeping and frozen processes.

## C API

Include `malvado/malvado.h`; include `malvado/platform.h` for platform counts.

```c
#include <stdio.h>
#include <malvado/malvado.h>
#include <malvado/platform.h>

static int report_diagnostics(MvContext *ctx) {
    MvDiagnosticSnapshot core = {.size = sizeof(core), .version = 1};
    MvPlatformDiagnosticSnapshot platform = {.size = sizeof(platform), .version = 1};
    if (mv_diagnostic_set_level(ctx, MV_DIAG_WARN) != MV_OK) return 0;
    if (mv_diagnostic_log(ctx, MV_DIAG_INFO, MV_DIAG_ORIGIN_HOST,
                          "ready", 5) != MV_OK) return 0;
    if (mv_diagnostic_snapshot(ctx, &core) != MV_OK) return 0;
    if (mv_platform_diagnostic_snapshot(&platform) != MV_OK) return 0;
    printf("ticks=%llu processes=%llu\n",
           (unsigned long long)core.actual_ticks,
           (unsigned long long)core.live_processes);
    return 1;
}
```

```c
MvResult mv_diagnostic_set_level(MvContext *ctx, MvDiagnosticLevel level);
MvResult mv_diagnostic_get_level(MvContext *ctx, MvDiagnosticLevel *out);
MvResult mv_diagnostic_log(MvContext *ctx, MvDiagnosticLevel level,
                           MvDiagnosticOrigin origin,
                           const void *bytes, size_t length);
MvResult mv_diagnostic_snapshot(MvContext *ctx, MvDiagnosticSnapshot *out);
MvResult mv_platform_diagnostic_snapshot(MvPlatformDiagnosticSnapshot *out);
```

Severity constants are `MV_DIAG_TRACE`, `MV_DIAG_DEBUG`, `MV_DIAG_INFO`,
`MV_DIAG_WARN`, `MV_DIAG_ERROR`, and `MV_DIAG_OFF`. Origins are
`MV_DIAG_ORIGIN_HOST`, `MV_DIAG_ORIGIN_GAME_LUA`,
`MV_DIAG_ORIGIN_GAME_RUST`, `MV_DIAG_ORIGIN_BINDING`,
`MV_DIAG_ORIGIN_ENGINE`, and `MV_DIAG_ORIGIN_BACKEND`. Availability bits are
`MV_DIAGNOSTIC_CORE_AVAILABLE`, `MV_DIAGNOSTIC_RETAINED_COMMANDS_AVAILABLE`,
`MV_PLATFORM_DIAGNOSTIC_WINDOW_AVAILABLE`, and
`MV_PLATFORM_DIAGNOSTIC_AUDIO_AVAILABLE`.

Set snapshot `size` to the exact structure size and `version` to 1. A bad size
or version returns `MV_INVALID_ARGUMENT` and leaves output unchanged. Core
context operations are owner-thread-only and return `MV_BUSY` during shutdown.
The core snapshot has `runtime`, `planned_ticks`, `actual_ticks`,
`dropped_seconds`, `successful_publications`, `logical_deaths`,
`status_changes`, `native_callbacks`, `messages_enqueued`, `messages_received`,
`live_processes`, `running_processes`, `sleeping_processes`,
`frozen_processes`, `queued_messages`, `owned_resources`,
`retained_resource_references`, `retained_commands`, `monotonic_time_ms`,
`current_process`, `callback_active`, `timestamp_available`, and `availability`.
Counters saturate at `UINT64_MAX`. The time is monotonic milliseconds from an
unspecified origin. Retained commands are valid only when their availability
bit is set; selective compositions do not provide this gauge.

The platform snapshot has `availability`, `window_end_calls`, `textures`,
`fonts`, `decoded_sound_samples`, `music_streams`, and `sound_instances`.
Unavailable fields have clear availability bits and zero values, including in
headless builds. Platform counts are shared-service counts, not context counts;
they represent allocations made by the adapter. `window_end_calls` resets on
successful window reopen. No explicit reset function exists. Logging has
bounded 4096-byte input and escaped stderr records. A NULL context uses a fixed
INFO threshold and is thread-safe; non-NULL context requires its owner thread.
New contexts start at INFO. A NULL-context log record has no context, tick, or
process metadata. ERROR is a severity and does not terminate the process.
Native callback counts increment after each callback returns, including errors.
Android context-logger stderr output has no guaranteed Logcat destination. The
snapshot does not estimate logical visual objects or playing voices; those
counts are not exposed.

## Rust API

These calls use the headless-compatible Rust gameplay API; no graphics feature
is needed for core stats.

```rust
use malvado::{Game, LogLevel};

let game = Game::new()?;
game.set_log_level(LogLevel::Warn)?;
game.log(LogLevel::Info, "ready")?;
let stats = game.stats()?;
println!("{} ticks", stats.tick.actual);
Ok::<(), malvado::Error>(())
```

`LogLevel` variants are `Trace`, `Debug`, `Info`, `Warn`, `Error`, and `Off`.
`Game` provides `set_log_level`, `log_level`, `log`, and `stats`, returning
`Result`. `DebugStats` contains copied runtime, tick, process, scheduler,
message, resource, and rendering values. Platform scopes are `Option` values
when available; builds without graphics report no platform services. `log`
accepts UTF-8 text. These calls are owner-thread-bound and do not reset counters.
`ProcessContext` provides the same `set_log_level`, `log_level`, `log`, and
`stats` operations by calling the same native-backed helpers as `Game`. Use
these in a process callback; the callback runs as a native process and cannot
borrow its owning `Game`. A process log includes the current process ID, and
`ProcessContext::stats()` reports that process while the callback is active.
The exact signatures are:

```text
fn set_log_level(&self, level: LogLevel) -> Result<(), Error>
fn log_level(&self) -> Result<LogLevel, Error>
fn log(&self, level: LogLevel, message: &str) -> Result<(), Error>
fn stats(&self) -> Result<DebugStats, Error>
```

`LogLevel::Off` is valid for the threshold but invalid for a log record.
`stats()` returns copied values; it does not reset or retain resources.

## Limits

These APIs expose counters and one clock sample. They do not measure
per-process duration, CPU time, frame latency, rendering cost, or resource
history. They cannot identify why a tick was slow. See
[runner timing](runner-timing.md) for logical and wall-clock timing. Further
profiling and inspection are proposals, not delivered APIs.
