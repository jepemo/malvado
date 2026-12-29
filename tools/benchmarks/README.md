# Process benchmark

See the [diagnostics benchmark](diagnostics/README.md) for logging throughput
measurements and their limits.

This benchmark creates 100 Lua processes. Each process yields 60 times. A monitor process waits for all workers to finish. It prints the time to create workers and the time from the end of creation until they finish. The run time includes scheduling, Lua resumes, worker cleanup, and the monitor. It does not measure rendering, audio, memory, or CPU time separately.

Build the headless debug runtime and run it from the repository root:

```sh
mise run build-headless
./build-lua-headless/malvado-run --headless tools/benchmarks/processes.lua
MALVADO_BENCH_PROCESSES=400 ./build-lua-headless/malvado-run --headless tools/benchmarks/processes.lua
```

The process count must be an integer from 1 to 1000. The default is 100. Run on the same machine and build type for comparisons. Close other workloads and repeat runs. These wall-clock results are not a graphics frame rate.

## Baseline

On 2026-10-30, a debug build on macOS 26.6.2, Apple M2 Pro, and Apple Clang 21.0.0 ran 100 workers with 60 yields each. Three runs after removing a full-state synchronization before every Lua resume (commit `3bb4ca9`, before later cadence changes) gave:

| Run | Creation (ms) | Completion (ms) |
| --- | ---: | ---: |
| 1 | 0.209 | 3.303 |
| 2 | 0.133 | 3.260 |
| 3 | 0.134 | 3.293 |

For context, three earlier runs of the same script with the pre-change debug runtime and headless execution took 101.660, 102.150, and 101.470 ms to complete. The earlier runtime included the graphics backend, but ran with `--headless`; the later build omitted it. This is a local comparison, not a guarantee for other workloads or machines. The scheduler still performs lookups that grow with process count. This does not measure per-process memory.

One separate run at 1000 workers reported 1.706 ms for creation and 146.428 ms for completion. On the same machine, `/usr/bin/time -l` reported 0.15 seconds of user CPU time and 5,324,800 bytes maximum resident set size for the whole runner process. This includes the Lua VM and benchmark, not just worker memory. The operating system's measurement and other workloads affect the result. Compare memory only with the same tool, system, build type, and workload.

## Rendering

The C render benchmark draws the same 50×50 PNG 1000 times per frame for 120 frames in an 800×600 window. It compares the screen-space FPS/stats HUD and process geometry overlays independently. Run from the repository root after `mise run build`:

```sh
./build/benchmark-render
./build/benchmark-render --hud-on
./build/benchmark-render --geometry-off
./build/benchmark-render --geometry-on
```

It reports average wall time for drawing calls and for the subsequent present and wait. The latter includes GPU submission, the display, and the 60 FPS frame limit; it is not a GPU timer. Geometry mode uses 100 native rectangle processes (half with automatically derived colliders and half with explicit colliders), plus 20 world obstacles, and enables collider, bounds, and world overlays. It does not measure Lua/Rust preparation, collision query throughput, or GPU-only time. The HUD comparison remains independent. VSync is not explicitly requested. Close the window to stop early. Use the same hardware, display settings, backend, image, window size, and frame limit for comparisons.

Smoke runs use three frames. For geometry measurements, both settings draw
the same scene and only the debug outlines change. One local macOS Debug run
per setting (120 frames each) measured:

| Geometry overlay | Draw calls (ms/frame) | Present and wait (ms/frame) |
| --- | ---: | ---: |
| Off | 23.740 | 1.889 |
| Colliders, bounds, and world on | 23.768 | 2.610 |

This pair is not enough to distinguish a small difference from run-to-run noise.

One local Debug-build comparison on macOS 26.6.2 with an Apple M2 Pro,
recorded 2026-12-03, measured:

| HUD | Draw calls (ms/frame) | Present and wait (ms/frame) |
| --- | ---: | ---: |
| Off | 0.322 | 17.559 |
| FPS and stats on | 0.410 | 17.223 |

This is one run per setting. The measured 0.088 ms difference is the cost in
this workload, not a general performance guarantee. Present and wait varies
with the display and is not a useful comparison from this single pair.

On the same macOS machine and a debug build, three runs measured 0.113, 0.111, and 0.112 ms for drawing calls per frame, and 17.511, 16.939, and 16.967 ms for present and wait per frame. These numbers do not include Lua processes or establish performance on other devices.

## Ownership traversal

Build the C benchmark and run it from the repository root:

```sh
cmake --build build --target ownership-benchmark
./build/ownership-benchmark
```

It creates a chain of 512 owned processes and queries the root's descendants ten times. It reports process CPU time for the queries only. It excludes creation and cleanup. Use the same compiler, build type and machine for comparisons. Repeat runs; this workload does not represent every game.

The current core follows owner links directly. It also follows separate creator links and prunes unused creation nodes. Queries still scan live processes and do not have a type index. Measure a representative game before adding an index; a wide tree or frequent type queries can have different costs from this chain.

On the local macOS development build, two runs of the 512-level, ten-query workload reported 1.656 ms and 1.631 ms of process CPU time. The `c_long_session` test also completes 5,000 rounds and 20,000 processes and resources, with pruning checks. These are implementation checks, not performance limits. They do not measure wide trees or frequent type-filtered queries.

## Process collision queries

Build the headless debug runtime and run both workloads from the repository root:

```sh
mise run build-headless
./build-lua-headless/process-collision-benchmark
./build-lua-headless/malvado-run --headless tools/benchmarks/process_collision.lua
```

Each workload creates 1,000 processes. The C benchmark measures 1,000 first-hit
queries with separated circles, 1,000 collider updates, and 1,000 first-hit
queries with all circles overlapping. The Lua benchmark measures 1,000 field
updates followed by 1,000 no-hit type queries. The reported times are process
CPU time; they exclude process creation and cleanup. The Lua measurement also
includes binding and field-access costs. The C benchmark uses all process types;
the Lua benchmark selects one type. Both smoke tests verify their results but
set no performance threshold.

On 2026-11-04, three debug runs on macOS, Apple M2 Pro, reported C miss times of
127.260, 127.014, and 124.883 ms; C update times of 0.801, 0.760, and 0.899 ms;
and C dense-hit times of 0.826, 0.758, and 0.900 ms. Lua update times were
3.948, 4.041, and 3.891 ms; Lua miss times were 131.995, 121.470, and
122.690 ms. These are local measurements, not platform guarantees.

After caching transformed bounds on collider updates, three debug runs on the
same local machine reported C miss times of 5.167, 4.881, and 4.952 ms; C
update times of 0.732, 0.687, and 0.711 ms; and dense-hit times of 0.795,
0.747, and 0.723 ms. Lua update times were 3.667, 4.051, and 3.904 ms;
Lua miss times were 4.988, 4.848, and 4.809 ms. This is a local comparison,
not a performance guarantee.

The implementation still scans live processes in creation order, but uses cached
bounds to reject distant candidates before shape intersection. Updates replace
the bounds atomically with the collider; invalid updates preserve both. This
linear scan can still become expensive at larger scales or with dense scenes.
`visual_collision_render_frequency` checks identical process collision and tick
traces with one and four rendered frames per tick.

## Table-heavy Lua workload

`tables.lua` runs one process for 600 ticks. Each tick updates 50,000 entries of
a 200,000-number array and replaces 3,000 small tables. It prints the CPU time
of this work in total and per tick (p50, p95 and p99). `live_kib` is the Lua
memory after a full collection at the end. The time does not include the
scheduler or rendering. The script sets no performance threshold.

Build a Release headless runtime and run it from the repository root:

```sh
cmake -S . -B build-lua-release -DCMAKE_BUILD_TYPE=Release -DMALVADO_BUILD_RAYLIB=OFF
cmake --build build-lua-release --parallel
./build-lua-release/malvado-run --headless tools/benchmarks/tables.lua
```

On macOS, put `/usr/bin/time -l` before the last command to get the peak memory
of the whole runner process (`maximum resident set size`).

## Lua 5.4.8 and Lua 5.5.1

On 2026-12-29, the same Malvado sources ran with both Lua versions on macOS
26.6.2, Apple M2 Pro and Apple Clang 21.0.0. Both were Release headless builds.
The runs alternated between the versions. Each cell shows the median and, in
parentheses, the lowest and highest value.

`tables.lua`, 10 runs with Lua 5.4.8 and 15 runs with Lua 5.5.1:

| Measurement | Lua 5.4.8 | Lua 5.5.1 |
| --- | ---: | ---: |
| Total CPU time (ms) | 671.5 (665.6–693.4) | 638.6 (625.2–644.3) |
| Tick p50 (ms) | 1.003 (0.994–1.033) | 0.969 (0.948–0.980) |
| Tick p95 (ms) | 1.160 (1.129–1.290) | 1.489 (1.424–1.563) |
| Tick p99 (ms) | 4.906 (4.723–5.065) | 3.737 (3.656–3.849) |
| Live Lua memory (KiB) | 14,268 | 11,550 |
| Peak process memory (MB) | 34.6 (34.5–34.7) | 41.4 (41.4–42.0) |

`processes.lua` with `MALVADO_BENCH_PROCESSES=1000`, 10 runs per version:

| Measurement | Lua 5.4.8 | Lua 5.5.1 |
| --- | ---: | ---: |
| Creation (ms) | 1.461 (1.432–1.624) | 1.342 (1.308–1.377) |
| Completion (ms) | 101.5 (99.9–102.9) | 100.8 (99.3–101.5) |
| Peak process memory (MB) | 6.27 (6.26–6.31) | 6.88 (6.82–6.91) |

`process_collision.lua`, 5 runs per version:

| Measurement | Lua 5.4.8 | Lua 5.5.1 |
| --- | ---: | ---: |
| Field updates (ms) | 4.167 (4.091–4.220) | 4.115 (4.029–4.159) |
| Miss queries (ms) | 2,106 (2,097–2,137) | 2,079 (2,046–2,092) |
| Peak process memory (MB) | 4.77 (4.73–4.80) | 4.88 (4.82–4.90) |

Lua 5.5.1 is worse in two measurements:

- **Peak memory:** about 20% higher in `tables.lua` and about 10% higher in
  `processes.lua`. Lua 5.5 waits until memory reaches 250% of the last
  collection before it starts a new one. Lua 5.4 waited until 200%. Five runs of
  `tables.lua` with `collectgarbage("param", "pause", 200)` had a peak of
  34.3–34.4 MB, the same level as Lua 5.4.8.
- **Tick p95:** about 28% higher in `tables.lua`. The cause is not confirmed. The
  setting above did not lower it (1.573–1.614 ms).

Live memory is about 19% lower and tick p99 is about 24% lower in `tables.lua`.
The other time differences are small.

These are local results from one machine that also ran other programs. They do
not cover rendering, other platforms or a complete game.
