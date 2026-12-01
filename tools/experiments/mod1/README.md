# Milestone 1 scheduler link experiment

For the production boundary on the current tree, run `mise run test-c`.
`c_process_only` reuses this experiment's C fixture without any source
projection. `c_process_boundary` checks the source includes and, on Unix, the
private archive members.

Run the historical experiment at its recorded revision. The current
`storage.py` projection expects fields that have since been removed from
`process.c` and cannot run against the current tree.

This experiment builds disposable static links. It does not change the
public API or CMake build.

Run it from the repository root:

```sh
python3 -B tools/experiments/mod1/run.py
```

The script writes all generated source, objects, archives, maps, and executables
under `$TMPDIR/malvado-scheduler-mod1` (or `--build-dir`). It builds with the
active C compiler and Release-style flags (`-O3 -DNDEBUG`). The fixture is
compiled separately without `NDEBUG`, so its assertions stay active in both
links.

The scheduler-only archive uses a disposable, checked projection of production
`process.c`, plus production `context.c`, `clock.c`, `schedule.c`, `game_path.c`,
and `entropy.c`. The projection removes complete camera, animation, drawing,
graphic, collision, and text-entry function definitions. It keeps non-capability
position, z, angle and scale operations where possible. It also removes
capability advancement/cleanup stages from tick and shutdown because their
entry points and state constructors are absent. Process storage and its layout
stay original, including capability fields and type declarations. These are a
known projection limitation, not evidence that the underlying types or layout
are isolated.

The scheduler-only executable links with no dead stripping. The guard checks
the whole archive for both definitions and unresolved references to optional
APIs, including exports from the optional objects in the combined build. It
also verifies the exact archive member list and checks both maps for the
expected optional objects. The combined archive uses unmodified
production `process.c` and includes optional modules as a positive control.
Both archives run the same focused fixture and the existing process lifecycle,
handle, termination, message ownership, and resource ownership tests. Test
assertions stay active while the archives use Release-style `-O3 -DNDEBUG`
flags. The process-handle test has an allocation-failure hook in the normal CMake
fixture. For that one test, the script builds a separate archive with the same
sources and Release flags, plus the same `calloc` redirection CMake uses. It
still checks that scheduler archive for optional definitions and references.
The script prints archive and fixture executable sizes.

The fixture checks priority order, messages, process handles, and owner-bound
resource cleanup. The process lifecycle suite adds sleep/freeze, genealogy,
error, and destructor paths. Not all public process APIs are available in the
scheduler-only projection.

Projection edits are guarded by exact source anchors and fail if those anchors
change. The script prints archive and executable sizes.

## Retained draw storage benchmark

Run on macOS with Apple Clang:

```sh
python3 -B tools/experiments/mod1/benchmark.py
mise run clean-builds
```

The benchmark projects production `process.c` with `storage.py` and keeps the
other core modules the same. Baseline stores the draw list in each process;
eager allocates draw state for every process at spawn; lazy keeps draw state in
a context-owned sorted array that grows on demand. All builds use `-O3 -DNDEBUG`.
The fixture's checks stay active and cover empty state, wrong-context and stale
references, process compaction, copied text, and exactly-once cleanup on clear,
retirement, and shutdown. Probe builds also inject allocation failures and
check ownership and rollback.

Each sample uses 1,024 processes and 300 scheduler ticks. Sparse stores two
boxes on 1 in 64 processes; dense stores two on every process. Churn stores two
on 1 in 4, kills 128 processes before every tick, and replaces them after it.
Every frame calls the retained draw count and visitor for every live process.
The fixture checks the scheduler step count, command count, and visit checksum.
No graphics backend is used. Six rounds by default rotate workload and variant
order; each sample starts a new executable. The summary reports median elapsed
nanoseconds per sample, split into setup, tick, count plus visit, kill, and spawn
plus draw setup for the replacements.

The script prints the external artifact directory. It contains generated source,
archives, executables, link maps, `timings.csv`, and `allocations.csv`. Use
`--build-dir` to choose a new directory outside the repository. The allocation
probe counts successful `malloc`, `calloc`, and `realloc` calls from projected
`process.c` through the end of the last frame, including a separate count for
the side storage. Timings use builds without those hooks. Requested bytes are
process capacity times `sizeof(Process)` plus side storage, sampled before
shutdown. The probe measures the same blocks with macOS `malloc_size`. These
figures do not include draw commands, scheduler scratch space, allocator
metadata, or total process memory.
