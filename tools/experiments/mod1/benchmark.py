#!/usr/bin/env python3
"""Build and measure the three disposable retained-draw storage variants."""

import argparse
import csv
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile

from run import BASE, OPTIONAL, ROOT
from storage import project


HERE = Path(__file__).resolve().parent
CC = ["xcrun", "clang"]
FLAGS = ["-std=c11", "-O3", "-DNDEBUG", "-D_DARWIN_C_SOURCE", "-Wall", "-Wextra",
         "-Isrc/include", "-Isrc/core"]
VARIANTS = ("baseline", "eager", "lazy")
WORKLOADS = ("sparse", "dense", "churn")
TIMERS = ("setup_ns", "tick_ns", "draw_ns", "kill_ns", "spawn_ns")
HOOKS = [f"-D{name}=mod1_{name}" for name in ("malloc", "calloc", "realloc", "free")]


def command(*args, capture=False):
    return subprocess.run(args, cwd=ROOT, check=True, text=True, capture_output=capture).stdout


def compile_object(source, target, *flags):
    command(*CC, *FLAGS, *flags, "-c", source, "-o", target)
    return target


def probe_source(source, variant):
    """Tag only sidecar allocation sites; measure usable bytes for the same scope as requested."""
    if variant != "baseline":
        old, new = {
            "eager": ("DrawState *draw = calloc(", "DrawState *draw = mod1_side_calloc("),
            "lazy": ("DrawEntry *entries = realloc(", "DrawEntry *entries = mod1_side_realloc("),
        }[variant]
        if source.count(old) != 1:
            raise SystemExit(f"probe allocation anchor drifted: {old}")
        source = source.replace(old, new, 1)

    side_measure = {
        "baseline": "",
        "eager": "for (size_t i = 0; i < p->count; ++i) bytes += malloc_size(p->items[i].draw);",
        "lazy": "if (p->draws) bytes += malloc_size(p->draws);",
    }[variant]
    return """#include <malloc/malloc.h>
void *mod1_side_calloc(size_t count, size_t size);
void *mod1_side_realloc(void *ptr, size_t size);
""" + source + f"""
size_t mod1_usable_bytes(MvContext *ctx)
{{
    MvProcesses *p = mv_context_processes(ctx);
    size_t bytes = p->items ? malloc_size(p->items) : 0;
    {side_measure}
    return bytes;
}}
"""


def build_variants(build):
    common = [compile_object(ROOT / path, build / f"{Path(path).stem}.o")
              for path in BASE + OPTIONAL]
    fixtures = {probe: compile_object(HERE / "benchmark.c", build / f"fixture-{probe}.o",
                                     *(["-DMOD1_PROBE"] if probe else []))
                for probe in (False, True)}
    source = (ROOT / "src/core/process.c").read_text()
    for variant in VARIANTS:
        projected = project(source, variant)
        for probe in (False, True):
            name = variant + ("-probe" if probe else "")
            process = build / f"{name}-process.c"
            process.write_text(probe_source(projected, variant) if probe else projected)
            obj = compile_object(process, process.with_suffix(".o"), *(HOOKS if probe else []))
            archive = build / f"lib{name}.a"
            executable = build / name
            command("xcrun", "ar", "rcs", archive, *common, obj)
            command(*CC, fixtures[probe], archive, "-lm", f"-Wl,-map,{executable}.map",
                    "-o", executable)
            result = command(executable, "check", variant, capture=True)
            print(f"{name}: {result.strip()}" + (" (with allocation failure injection)" if probe else "")
                  + f"; archive={archive.stat().st_size} B executable={executable.stat().st_size} B",
                  flush=True)


def measure(executable, workload):
    output = command(executable, workload, capture=True)
    return {key: int(value) for key, value in (field.split("=") for field in output.split())}


def rotate(items, offset):
    offset %= len(items)
    return items[offset:] + items[:offset]


def save_csv(path, rows):
    with path.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def run_batch(build, rounds):
    # Each launch gets a fresh context. Rotate order to spread start-of-round effects.
    samples = []
    for index in range(rounds):
        for workload in rotate(WORKLOADS, index):
            for variant in rotate(VARIANTS, index + WORKLOADS.index(workload)):
                samples.append(dict(round=index + 1, workload=workload, variant=variant,
                                    **measure(build / variant, workload)))
    save_csv(build / "timings.csv", samples)

    allocations = []
    for workload in WORKLOADS:
        for variant in VARIANTS:
            probe = measure(build / f"{variant}-probe", workload)
            for timer in TIMERS:
                del probe[timer]  # Instrumentation is not part of the timing runs.
            matching = [row for row in samples if (row["workload"], row["variant"]) ==
                        (workload, variant)]
            if any(row[key] != probe[key] for row in matching for key in probe if key in row):
                raise SystemExit(f"native and probe workloads disagree: {variant}/{workload}")
            allocations.append(dict(workload=workload, variant=variant, **probe))
            times = " ".join(f"{key}={median(row[key] for row in matching):.0f}" for key in TIMERS)
            print(f"{workload:6} {variant:8} items={probe['items']} B side={probe['side']} B"
                  f" usable={probe['usable']} B allocations={probe['allocations']}"
                  f" (side={probe['side_allocations']}) visits={probe['visited']} median {times}")
    save_csv(build / "allocations.csv", allocations)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, help="new directory outside the repository")
    parser.add_argument("--rounds", type=int, default=6)
    args = parser.parse_args()
    if sys.platform != "darwin":
        parser.error("this experiment requires macOS and Apple Clang")
    if args.rounds < 2:
        parser.error("use at least two rounds")
    build = (args.build_dir or Path(tempfile.mkdtemp(prefix="malvado-mod1-draw-"))).resolve()
    if build == ROOT or ROOT in build.parents:
        parser.error("build directory must be outside the repository")
    if args.build_dir:
        build.mkdir()
    version = command(*CC, "--version", capture=True)
    if not version.startswith("Apple clang"):
        parser.error("xcrun clang did not select Apple Clang")
    print(version.strip(), flush=True)
    print(f"Artifacts: {build}", flush=True)
    build_variants(build)
    run_batch(build, args.rounds)


if __name__ == "__main__":
    main()
