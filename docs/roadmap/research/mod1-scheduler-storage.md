# MOD1.1: Scheduler link and process state (#110)

## Baseline and link boundary

Reproduced [MOD0](modular-architecture-experiments.md) on `main` at
`fb271b3ff84c339fd7bb1912061390f0abfecf77` on macOS 26.6.2 arm64, Apple M2 Pro,
Apple Clang 21 and CMake 3.31.6. #95 moved the roadmap, and #109 fixed the
Release visual fixtures. The C-only Release core was 84,544 B, C messages was
110,320 B and printed `Received ping`, and `Process` was 464 B. The standalone
animation test passed again (2,144 B archive, 34,960 B executable; only `free`,
`malloc` and `memcpy` unresolved in the animation object).

The Release C messages and C Catch! maps both load these core members:
`clock`, `schedule`, `context`, `game_path`, `process`, `entropy`, `animation`,
`collision`, `camera`, `graphic` and `text`. The message consumer includes only
the public `malvado/malvado.h` and does not call those last five families.
Catch! also includes platform and graphic headers. Its link loads the
`raylib`, `image`, `input`, `time` and `text` members of the platform archive,
plus the raylib library and macOS frameworks. Release Catch! was 1,598,592 B;
its platform archive was 64,808 B, and headless `malvado-run` was 584,072 B.

`context.c` needs the clock, path resolution and the process manager. The
production change gives those manager declarations a private header, so context
creation no longer includes camera-adjacent visual, drawing, animation and text
declarations through `process.h`. `process.c` still needs the capability
headers, including `animation_internal.h` and `collision_internal.h`.

The [experiment tools](../../../tools/experiments/mod1/README.md) project
`process.c` outside the source tree. They remove optional entry points and the
lifecycle stages for state that cannot be created through the remaining APIs.
The result uses the original scheduler, clock, game path, process record and
core cleanup. It has no substitute implementations. Both links pass the same
message/lifecycle fixture and five existing C tests with active assertions.
`ar`, `nm` and the map verify the scheduler link without dead stripping:

| Release-style link | Archive (B) | Same fixture executable (B) |
| --- | ---: | ---: |
| Combined control | 83,632 | 111,048 |
| Scheduler projection | 35,128 | 72,552 |

The experiment archive lists only `clock`, `schedule`, `context`, `game_path`,
`entropy` and the projected process object. The size comparison is between
these two links, not a prediction for a standard game. The scheduler projection
still allocates the full process record.

## State and dependency inventory

| Owner | Current state and operations | Dependencies to preserve |
| --- | --- | --- |
| Native context and scheduler | Clock, tick counters, runtime and process IDs, process array, priority, type, status, step/destroy callbacks, parent/creator lineage, end reasons, handles and mailbox. Context also stores game/assets paths. | One registry and owner thread. Core resources can outlive processes or context when retained; they are not graphics state. Priority ordering, mailbox copy/release and spawn from user cleanup stay in core. |
| Shared process properties | `x`, `y`, angle, scale and render depth (`z`). | Position is read by camera follow and by C/Lua/Rust even without a graph. Collision (including world movement) and rendering share position, angle and scale. `z` orders drawing, not scheduler execution. Keep these fields where they are in the first extraction. |
| Draw commands | Per-process head, tail and count; ordered nodes, copied strings and owned platform data. | Independent of graph presence and transform storage. Host applies clip and camera/scroll offsets. Lua and Rust clear commands at activation, so sleep/freeze or a deferred poll can retain them. |
| Graph and animation | Primitive graphic or owned platform graph, destructor, animation definition/state/rate/tick and optional frame sampler. | Native tick advances after cleanup and compaction, only for eligible running processes, skipping a clock assigned in that tick. A sampled frame changes the graph shape. Renderer flushes queued texture uses before graph lifetime can end. |
| Collision | Mode, bound shape, transform and bounds. | `refresh_collider` reads shared transform and current graph/frame shape unless the collider is explicitly set or disabled. Preserve explicit overrides and selected world movement semantics. |
| Text registry | Context IDs, entries, optional process owner, copied text and retained font/platform binding. | Owner-bound text is released after the process destructor and owner resource release in tick cleanup. Shutdown releases text after processing user destructors and resources. This is separate from retained draw text commands. |
| Camera and view | Registry and main-camera default; per-process camera ID, region and scroll factors. | Camera follow reads live process position. Render resolves camera, host clip, region and scroll before drawing graph/commands. Closing a selected camera leaves its identity selected; resolving it returns `MV_NOT_FOUND`. |

## Storage measurements

Retained drawing exercises real ownership without requiring graph/collider
migration. The benchmark runs the original command creation, visit and release
paths with three layouts: inline baseline, fixed eager sidecar (one 24-byte
allocation per spawn plus a pointer), and lazy context-owned sorted vector.
The vector stores only process IDs with commands; its context provides runtime
identity. Public-facing calls still resolve the full `MvProcessRef` and check
liveness. Entries follow the ID, not an array index or address.

Six rotated runs per workload used the same `-O3 -DNDEBUG` flags, 1,024
processes and 300 ticks, with 1/64, all, or 1/4 of processes holding commands
(sparse, dense and churn). Churn killed and replaced 128 processes per frame.
The script writes per-run CSVs, archives and maps. Correctness checks cover
absent defaults, cross-context same IDs, stale references, copied text,
compaction and exactly-once cleanup. Allocation probes cover failed node, text,
eager initialization and lazy growth, including no transfer on failure.

| Layout | Record (B) | Requested / `malloc_size` (B), sparse | Dense | Churn | Sidecar allocations, sparse / dense / churn |
| --- | ---: | ---: | ---: | ---: | ---: |
| Inline | 464 | 475,136 / 475,136 | 475,136 / 475,136 | 475,136 / 475,136 | 0 / 0 / 0 |
| Fixed eager | 448 | 483,328 / 491,520 | 483,328 / 491,520 | 483,328 / 491,520 | 1,024 / 1,024 / 39,424 |
| Lazy keyed | 440 | 451,072 / 459,264 | 483,328 / 491,520 | 458,752 / 466,944 | 2 / 8 / 6 |

The byte totals cover the reserved process array and draw-state storage at the
end of a sample. They exclude command payloads, lineages, tick scratch, other
allocations and allocator metadata. The keyed vector retains its high-water
capacity until shutdown. These are not measurements of total memory.
The probe counted 1,371 / 2,395 / 1,373 successful allocator calls in sparse,
3,387 / 4,411 / 3,395 in dense, and 59,451 / 98,875 / 59,457 in churn
(inline / eager / lazy). These counts cover `process.c`, not the whole engine.

| Workload / layout | Setup | Tick | Draw lookup + visit | Kill signals | Replace + draw setup |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sparse inline | 0.082 | 3.075 | 106.585 | — | — |
| Sparse eager | 0.093 | 3.337 | 105.532 | — | — |
| Sparse lazy | 0.079 | 3.111 | 112.494 | — | — |
| Dense inline | 0.502 | 3.051 | 107.692 | — | — |
| Dense eager | 0.494 | 3.306 | 105.961 | — | — |
| Dense lazy | 0.552 | 3.103 | 125.198 | — | — |
| Churn inline | 0.188 | 8.824 | 107.524 | 33.488 | 7.574 |
| Churn eager | 0.182 | 20.285 | 106.653 | 33.496 | 7.851 |
| Churn lazy | 0.190 | 10.192 | 121.916 | 23.754 | 8.207 |

Times are median milliseconds per sample, not per operation. Tick includes
retirement. For example, churn tick ranges were 8.57–8.90 ms inline, 19.35–21.16
ms eager and 10.04–10.42 ms lazy. Dense draw ranges were 106.84–110.12 ms inline
and 124.16–126.22 ms lazy. Sparse inline draw varied more (106.09–128.01 ms).
Draw timing includes the existing live-process lookup and no GPU work. Kill
signal timing also includes the existing process scans; it does not isolate a
store operation. Native archive/executable sizes were 84,096/112,888 B inline,
84,256/112,888 B eager, and 85,480/112,968 B lazy.

## Recommendation for MOD1.2

Choose **lazy context-owned state keyed by process ID** for the first retained
draw extraction. It removes the per-process draw fields and does not allocate
draw state for a worker or a context that never draws. The eager sidecar adds
an allocation and failure path to every spawn and uses more memory at every
density tested. The lazy prototype uses less memory in sparse and churn, but
takes about 16% longer for dense draw count plus visit and uses more memory
than inline at that density. Use the sorted vector as the first implementation
to validate, with at most one lookup per render visit. Check its ordered
insertion and removal cost with a dense churn trace before making it the
default. If that path is too costly, keep the same lazy ownership and use an
ID-keyed table with cheap removal. Preserve render order from the existing
process snapshot, not from capability storage order.

```text
C / Lua / Rust -> one native context -> one process manager (IDs, liveness, tick)
                            |                    |
                            |             live process ID
                            v                    v
                    private draw service -> retained command nodes
                                                 |
                                     copied text / owned platform data
Host renderer -> existing ordered process snapshot -> borrow commands -> flush

Tick retirement: retire handle -> release mailbox -> release graph/animation
                 -> detach and release commands -> user destructor
                 -> owner resources -> owner text -> compact -> advance clocks
```

1. Keep the manager header seam and add a private draw service at the existing
   context/host integration boundary. Keep the C symbols, installed targets,
   Lua flat properties and Rust calls. Reuse the live resolver. Commit a draw
   entry only after all fallible work succeeds. Keep the service empty until
   first use; no second process registry or public composition API.
2. Invoke draw retirement at the current pre-destructor point for tick and
   shutdown. Capture the ID before clearing the slot. Remove the entry before
   releasing its owned data. Do not retain a borrowed process or draw entry
   across a user destructor. Keep owner-thread access and the renderer's
   existing callback and flush rules. Check replacement, rendering, failure,
   stale reference and spawn-from-destructor behavior against the baseline.
3. Extract the context text registry next, retaining its different late
   cleanup phase. Separate camera/view state behind shared transform reads.
   Move graph, animation and automatic collider logic in coordinated steps:
   keep the final tick stage and the graph-shape dependency explicit. Retain
   shared transforms until measurements justify a separate spatial store.
4. Require the no-dead-strip link guard on real internal builds before calling
   MOD1 complete. Run C, Lua headless, graphical Debug/Release and relocated
   Rust SDK checks after each extraction. Check dense render/churn before moving
   other state. Keep platform services grouped where their lifetimes require
   it. No ECS, generic slots or extension loader are needed for these steps.

## Reproduce and verify

Use the C-only, Lua headless and graphical commands in the
[MOD0 baseline](modular-architecture-experiments.md#fresh-release-baselines),
including #109's Debug/Release visual settings and null audio option. Run:

```sh
p="$TMPDIR/opencode/issue-110"
python3 -B tools/experiments/mod1/run.py --build-dir "$p/scheduler"
python3 -B tools/experiments/mod1/benchmark.py --build-dir "$p/storage"
mise run test-rust
mise run clean-builds
```

For a map of a standard consumer built with CMake's Makefiles, rerun its
`CMakeFiles/<target>.dir/link.txt` command from the build directory with
`-Wl,-map,/absolute/path/to/output.map`. Use targets `example-c-messages` and
`example-c-catch`. The prototype scripts write maps themselves.

C-only Release (102/102), Lua headless Release (233/233), and the relocated Rust
SDK in Debug and Release (including `counter` and `world`) passed. Visual
Debug and Release each passed 65/65 when run without other build/test jobs.
An earlier concurrent Release run failed the frame minimum in
`visual_world_example`; the subsequent serial run passed. Release Catch!
initialized a 640 × 360 window and stayed up for the three-second smoke test.
These checks cover macOS only and do not test physical audio or a full
manual playthrough.
