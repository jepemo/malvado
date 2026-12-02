# Diagnostics overhead benchmark

This benchmark runs the same native C workload against two installed SDKs:
one from `main`, and one from the diagnostics feature tree. It measures process
scheduling, process-owned native resources, and queued messages. The filtered
case adds one INFO log attempt per process activation with a WARN threshold. The
baseline has no logger, so it uses the equivalent caller-side severity check
and emits no output.

Build two Release SDKs with the same compiler and options. For example, from a
temporary worktree at the baseline revision and from the feature checkout:

```sh
cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/tmp/malvado-sdk \
  -DMALVADO_BUILD_LUA=OFF -DMALVADO_BUILD_RAYLIB=OFF
cmake --build build-bench --config Release --parallel
cmake --install build-bench --prefix /tmp/malvado-sdk --config Release
```

Use separate build directories and prefixes for the baseline and feature SDKs.
Then run from the feature checkout:

```sh
python3 tools/benchmarks/diagnostics/compare.py \
  --baseline-sdk /tmp/malvado-sdk-main \
  --feature-sdk /tmp/malvado-sdk-feature
```

The tool compiles one Release consumer against each SDK, alternates run order,
and reports the median of seven rounds. Each sample creates 128 processes,
allocates one 64-byte process-owned resource per process, queues four messages
per process, and executes 2,000 scheduler ticks. The output is wall time for the
whole workload, including context creation and destruction. It is a small
repeatable comparison, not a general performance claim. Run on an otherwise
idle machine and keep compiler, build options, SDK architecture, and power mode
the same. Use `--rounds N` for more samples; at least three are required.

## Local sample

One Release run on Apple M2 Pro with AppleClang 21 and seven rounds measured:

| SDK | Scheduler and resource workload | Filtered-log workload |
| --- | ---: | ---: |
| `main` baseline | 2.801 ms | 2.883 ms |
| diagnostics feature | 2.944 ms | 4.098 ms |

The feature workload was 5.1% slower than baseline in this run. Its filtered
logging workload was 42.1% slower than the baseline caller-side severity check.
These are local measurements, not performance guarantees. The filtered case
includes a native API call on the feature SDK and a runtime severity comparison
on baseline.
