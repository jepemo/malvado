# Issue #111 production draw benchmark

## Method

This final run compares the candidate working tree with the pinned Release
baseline `84502bfacab1a8655e34c7cf27e7e4d64894fdad` in a detached external Git
worktree. Both variants use real CMake `malvado_core` targets built with
AppleClang 21 in Release mode. Lua, raylib, assets and the CLI are disabled for
the benchmark. A single explicit-check fixture links each resulting archive.
It does not use a projection or experiment-only process helper.

The fixture follows the 1,024-process / 300-frame workload and checks scheduler
steps, counts, visitation totals and checksum. Six workloads run once per paired
round for six rounds. Workload order rotates and baseline/candidate order
alternates:

| Workload | Draw density | Other work |
| --- | --- | --- |
| `sparse` | Two boxes on 1 in 64 processes | steady population |
| `dense` | Two boxes on every process | steady population |
| `churn` | Two boxes on 1 in 4 processes | kill 128 before each tick; replace after it |
| `dense-churn` | Two boxes on every process | kill 128 before each tick; replace after it |
| `clear-sparse` | Sparse | clear all every frame; alternate rebuild and empty frames |
| `clear-dense` | Dense | clear all every frame; alternate rebuild and empty frames |

The table gives candidate minus baseline, as a median across six paired rounds
divided by 300 frames. Positive values mean the candidate took longer. `count`
and `visit` cover all 1,024 processes per frame; other values are elapsed time
per frame. Values are rounded to the nearest 0.1 microsecond.

## Results

| Workload | Count delta | Visit delta | Tick delta | Update delta | Kill delta | Spawn delta |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| sparse | +9.3 us (+4.6%) | +10.8 us (+5.4%) | +0.0 us (+0.4%) | — | — | — |
| dense | +23.6 us (+11.6%) | +25.5 us (+12.4%) | +1.3 us (+12.1%) | — | — | — |
| churn | +18.8 us (+9.5%) | +18.9 us (+9.5%) | -9.3 us (-30.5%) | — | -33.1 us (-29.1%) | -0.1 us (-0.4%) |
| dense-churn | +14.2 us (+6.9%) | +10.2 us (+4.7%) | -7.4 us (-21.6%) | — | -34.2 us (-29.5%) | +2.7 us (+2.8%) |
| clear-sparse | +12.3 us (+6.1%) | +17.1 us (+8.7%) | +0.6 us (+5.5%) | +5.0 us (+2.6%) | — | — |
| clear-dense | +12.1 us (+6.1%) | +12.1 us (+6.1%) | +0.4 us (+3.4%) | +18.9 us (+4.7%) | — | — |

Draw count and visitor time regress in all six workloads. Tick and churn
measurements vary by workload; this bounded microbenchmark is not a game-level
performance result. It does not measure renderer cost, Lua binding overhead,
or frame time on a real game.

## Production allocation probe

One untimed sample per variant and workload on macOS 26.6.2 arm64, AppleClang
21 and CMake 3.31.6. The baseline is `84502bf`; the candidate engine is
`68451b2`, with the updated fixture used for both builds. Work counts and
checksums matched in all six pairs. DWARF from the two Release builds reports
`sizeof(Process)` as **464 → 160 bytes** (65.5% smaller). At the fixture's
1,024-slot capacity, the process array alone requests **475,136 → 163,840
bytes**, before allocator rounding. The record size excludes all separate
allocations owned by the process or context.

Each cell shows baseline → candidate. Memory values are in bytes.

| Workload | Successful allocation calls | Cumulative requested bytes | Peak live usable bytes | Retained usable bytes before destroy |
| --- | ---: | ---: | ---: | ---: |
| `sparse` | 1,375 → 1,380 | 5,951,525 → 5,335,663 | 576,864 → 266,672 | 560,480 → 250,288 |
| `dense` | 3,391 → 3,402 | 6,145,061 → 5,658,223 | 770,400 → 524,720 | 754,016 → 508,336 |
| `churn` | 59,455 → 59,464 | 9,991,205 → 9,406,063 | 622,944 → 328,112 | 606,560 → 311,728 |
| `dense-churn` | 118,591 → 118,602 | 15,668,261 → 15,181,423 | 770,400 → 524,720 | 754,016 → 508,336 |
| `clear-sparse` | 6,175 → 6,180 | 6,412,325 → 5,796,463 | 576,864 → 266,672 | 557,408 → 247,216 |
| `clear-dense` | 310,591 → 310,602 | 35,636,261 → 35,149,423 | 770,400 → 524,720 | 557,408 → 311,728 |

The probe redirects `malloc`, `calloc`, `realloc`, and `free` calls compiled
into `malvado_core`. Each successful allocation or resize counts once, and
each resize adds its full requested size to the cumulative total. The peak
tracks the sum of live blocks' `malloc_size` values after allocator calls;
it does not see temporary copies inside `realloc`. Retained bytes use the
same measure after frame 300, immediately before context destruction. Both
clear workloads end with no live commands. Every run ended with zero tracked
live bytes after destruction.

Usable bytes include allocator size-class rounding. They exclude allocator
metadata, unused pages kept by the allocator, and allocations outside the
redirected core calls. Cumulative requested bytes count repeated allocations
over time. None of these metrics measures total engine memory or process RSS.
The fixture does not exercise camera overrides, text, graphs, animation,
colliders, the bindings, or the renderer.

The smaller process array outweighs the new draw storage in all six samples:
peak live usable bytes fell by 32–54%. Allocations increased by 5–11 calls
per run: one standard composition allocation plus the draw service and table
growth. The draw table keeps its largest capacity until context destruction,
even when empty. Removal still frees the command nodes. The baseline has no
separate draw table; its list headers are part of every `Process`.

| Workloads | Retained table slots | Requested bytes (32 B/slot + 24 B service) | Retained usable bytes |
| --- | ---: | ---: | ---: |
| `sparse`, `clear-sparse` | 32 | 1,048 | 1,056 |
| `churn` | 512 | 16,408 | 16,416 |
| `dense`, `dense-churn`, `clear-dense` | 2,048 | 65,560 | 65,568 |

The usable draw-storage values follow from the tracked totals after accounting
for the identical command payloads. In the clear workloads, subtracting the
candidate's pre-draw snapshot from its final snapshot gives the empty service
and table directly. The graphics service also keeps its pointer array at its
largest capacity after use, until context destruction; this probe never creates
it. Camera/view and text entries allocate nodes on use without reserving an
array of unused entries.

At the common checkpoint after spawning all 1,024 workers and before any draw,
the standard context recorded **1,043 → 1,044 calls** and **557,408 → 246,160
live usable bytes**. The extra call creates the standard composition once per
context (80 requested bytes on this build), including the main camera registry
and empty service pointers. Default workers create no per-process gameplay
nodes or optional store capacity. The private process-only context omits the
standard composition altogether; its real messages fixture verifies the link
boundary separately and is not included in the allocation table.

## Actual CMake archive and link evidence

The builds used for final integration evidence are under
`$TMPDIR/opencode/final-111.VVQYpv/` (macOS arm64, AppleClang 21, CMake 3.31.6).
The pinned baseline and candidate CMake Release `malvado_core` archive sizes
are 84,544 bytes and 94,424 bytes. The private candidate
`malvado_process_core` archive is 37,200 bytes. These are archive file sizes,
not executable, installed SDK or live-memory sizes.

`ar -t`/`nm` inspection showed that the private process archive contains
`version`, `clock`, `schedule`, `context`, `game_path`, `process` and `entropy`
objects. Its unresolved symbols reference other scheduler/path objects and
system C functions; no camera, graphic, animation, collision, draw-service or
text-service implementation symbol is referenced. The CMake `c_process_only`
fixture force-loads that whole private archive and passed. The ordinary C
messages example linked the standard archive and passed its CTest smoke test.
The standard C Catch! example linked with the raylib platform archive. Its
executable is 1,635,216 bytes; the actual linker map and executable are
`$TMPDIR/opencode/final-111.VVQYpv/catch-link.map` and
`$TMPDIR/opencode/final-111.VVQYpv/graphics/example-c-catch`. Catch! was
compiled and linked, not run as an interactive game in this final check.

The candidate retains the ordinary self-contained `malvado_core` archive.
The scheduler-only archive is private: it is not installed or exported. This
proves a tested process/messages consumer boundary, not a public modular SDK or
independent service targets. Link-map and archive-size evidence applies only to
this macOS toolchain and configuration.

## Reproduction

From the repository root:

```sh
python3 -B tools/benchmarks/process-draw/run.py \
  --build-dir "$TMPDIR/opencode/final-111.VVQYpv/production-benchmark"
p="$TMPDIR/opencode/pr116-review-alloc"
python3 -B tools/benchmarks/process-draw/run.py --allocation-probe \
  --baseline 84502bfacab1a8655e34c7cf27e7e4d64894fdad --build-dir "$p"
xcrun dwarfdump --name=Process "$p"/*-release-alloc/libmalvado_core.a
# Follow each Process typedef's DW_AT_type offset in the process.c.o member.
# Read DW_AT_byte_size for that structure:
xcrun dwarfdump --debug-info "$p"/*-release-alloc/libmalvado_core.a
cmake -S . -B "$TMPDIR/opencode/final-111.VVQYpv" \
  -DCMAKE_BUILD_TYPE=Release -DMALVADO_BUILD_LUA=OFF \
  -DMALVADO_BUILD_RAYLIB=OFF -DMALVADO_BUILD_ASSETS=OFF \
  -DMALVADO_BUILD_CLI=OFF
cmake --build "$TMPDIR/opencode/final-111.VVQYpv" --config Release \
  --target malvado_core malvado_process_core process-only-test example-c-messages \
  --parallel
ctest --test-dir "$TMPDIR/opencode/final-111.VVQYpv" -C Release \
  -R 'c_process_only|c_process_boundary|c_messages_example' --output-on-failure
```

The benchmark runner stores its 72 timed samples in `timings.csv`, or its 12
untimed workload samples in `allocations.csv` with `--allocation-probe`. It removes
the detached baseline worktree when it exits. To capture a Catch! linker map,
configure a graphics-enabled Release build with
`-DCMAKE_EXE_LINKER_FLAGS_RELEASE="-Wl,-map,$TMPDIR/opencode/final-111.VVQYpv/catch-link.map"`
and build the CMake target `example-c-catch`. Run `mise run clean-builds` after
any repository-local test batch, as required by the development workflow.

## Final test record

On macOS only, the final test batch recorded C 105/105, Lua 244/244, Rust
Debug and Release plus CLI passed, and serial visual tests passed 65/65 in each
mode. The C messages and scheduler-only smoke tests also passed. The graphical
Catch! integration target compiled and linked, but did not receive an
interactive run. No cross-platform result is implied.
