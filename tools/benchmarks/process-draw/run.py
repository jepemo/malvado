#!/usr/bin/env python3
"""Build and run paired production process-draw benchmarks."""

import argparse
import csv
import os
from pathlib import Path
import shlex
import statistics
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[3]
WORKLOADS = ("sparse", "dense", "churn", "dense-churn", "clear-sparse", "clear-dense")
FIELDS = ("setup_ns", "tick_ns", "update_ns", "count_ns", "visit_ns", "kill_ns", "spawn_ns")
PROBE_FIELDS = ("alloc_calls", "requested_bytes", "peak_usable_bytes", "retained_usable_bytes",
                "post_destroy_usable_bytes", "worker_alloc_calls", "worker_usable_bytes")
WORK_FIELDS = ("frames", "processes", "stride", "steps", "counted", "visited", "checksum")
DEFAULT_BASELINE = "84502bfacab1a8655e34c7cf27e7e4d64894fdad"


def run(command, **kwargs):
    print("+", shlex.join(map(str, command)), flush=True)
    return subprocess.run(command, check=True, **kwargs)


def build(source, build_dir, allocation_probe):
    flags = []
    if allocation_probe:
        redirects = " ".join(f"-D{name}=mv_probe_{name}" for name in ("malloc", "calloc", "realloc", "free"))
        flags = [f"-DCMAKE_C_FLAGS=-g {redirects}"]
    run(["cmake", "-S", source, "-B", build_dir, "-DCMAKE_BUILD_TYPE=Release",
         "-DMALVADO_BUILD_LUA=OFF", "-DMALVADO_BUILD_RAYLIB=OFF",
         "-DMALVADO_BUILD_ASSETS=OFF", "-DMALVADO_BUILD_CLI=OFF", *flags])
    run(["cmake", "--build", build_dir, "--config", "Release", "--target", "malvado_core",
         "--parallel"])


def median(values):
    return statistics.median(values)


def probe(build_dir, executables):
    rows = []
    for workload in WORKLOADS:
        pair = []
        for variant, executable in executables.items():
            result = run([executable, workload], cwd=build_dir, text=True, stdout=subprocess.PIPE)
            print(result.stdout.strip(), flush=True)
            values = dict(item.split("=", 1) for item in result.stdout.split())
            if values["workload"] != workload:
                raise RuntimeError(f"{variant} reported the wrong workload for {workload}")
            pair.append(tuple(values[field] for field in WORK_FIELDS))
            rows.append({"variant": variant, **values})
        if pair[0] != pair[1]:
            raise RuntimeError(f"HEAD and candidate performed different work for {workload}")

    path = build_dir / "allocations.csv"
    with path.open("w", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=("workload", "variant", *WORK_FIELDS, *PROBE_FIELDS))
        writer.writeheader()
        writer.writerows(rows)
    print(f"Allocation samples: {path}", flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path,
                        default=Path(tempfile.gettempdir()) / "malvado-process-draw-111")
    parser.add_argument("--rounds", type=int, default=6)
    parser.add_argument("--baseline", default=DEFAULT_BASELINE,
                        help="baseline git revision (default: pinned review baseline)")
    parser.add_argument("--allocation-probe", action="store_true",
                        help="run one untimed allocation sample per variant and workload (macOS)")
    args = parser.parse_args()
    if args.allocation_probe and sys.platform != "darwin":
        parser.error("--allocation-probe requires macOS malloc_size")
    if args.rounds != 6:
        parser.error("the bounded benchmark uses exactly six paired rounds")
    build_dir = args.build_dir.resolve()
    baseline = subprocess.run(["git", "rev-parse", "--verify", f"{args.baseline}^{{commit}}"],
                               cwd=ROOT, check=True, text=True, capture_output=True).stdout.strip()
    candidate = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT,
                               check=True, text=True, capture_output=True).stdout.strip()
    dirty = bool(subprocess.run(["git", "status", "--porcelain"], cwd=ROOT,
                                check=True, text=True, capture_output=True).stdout.strip())
    print(f"Baseline revision: {baseline}; candidate revision: {candidate}; working tree dirty: {str(dirty).lower()}", flush=True)
    if build_dir == ROOT or ROOT in build_dir.parents:
        parser.error("build directory must be outside the repository")
    build_dir.mkdir(parents=True, exist_ok=True)
    worktree = build_dir / "head-worktree"
    if worktree.exists():
        parser.error(f"worktree path already exists: {worktree}; remove it or choose another build dir")

    rows = []
    worktree_added = False
    try:
        run(["git", "worktree", "add", "--detach", worktree, baseline], cwd=ROOT)
        worktree_added = True
        executables = {}
        for name, source in (("head", worktree), ("candidate", ROOT)):
            suffix = "-alloc" if args.allocation_probe else ""
            core_dir = build_dir / f"{name}-release{suffix}"
            build(source, core_dir, args.allocation_probe)
            executable = build_dir / f"fixture-{name}{suffix}"
            fixture_flags = ["-DMV_ALLOCATION_PROBE"] if args.allocation_probe else []
            run(shlex.split(os.environ.get("CC", "cc")) + ["-std=c11", "-O3", "-DNDEBUG",
                 *fixture_flags,
                 "-Isrc/include", "-Isrc/core", ROOT / "tools/benchmarks/process-draw/fixture.c",
                 core_dir / "libmalvado_core.a", "-lm", "-o", executable], cwd=source)
            executables[name] = executable

        if args.allocation_probe:
            probe(build_dir, executables)
            return

        for round_index in range(args.rounds):
            rotated = WORKLOADS[round_index:] + WORKLOADS[:round_index]
            for workload in rotated:
                variants = ("head", "candidate") if (round_index + WORKLOADS.index(workload)) % 2 == 0 else ("candidate", "head")
                for variant in variants:
                    executable = executables[variant]
                    result = subprocess.run([executable, workload], cwd=build_dir, text=True,
                                            capture_output=True)
                    if result.returncode:
                        raise RuntimeError(f"{variant} {workload} failed: {result.stderr.strip()}")
                    print("+", shlex.join([str(executable), workload]), flush=True)
                    print(result.stdout.strip(), flush=True)
                    values = dict(item.split("=", 1) for item in result.stdout.strip().split())
                    if values.get("workload") != workload:
                        raise RuntimeError(f"{variant} reported the wrong workload for {workload}")
                    rows.append({"round": round_index + 1, "workload": workload,
                                 "variant": variant, **values})
                    pair_rows = [row for row in rows if row["round"] == round_index + 1 and row["workload"] == workload]
                    if len(pair_rows) == 2:
                        signatures = [tuple(row[field] for field in WORK_FIELDS) for row in pair_rows]
                        if signatures[0] != signatures[1]:
                            raise RuntimeError(f"baseline and candidate performed different work for {workload}")

        timing_path = build_dir / "timings.csv"
        with timing_path.open("w", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=("round", "workload", "variant", "frames",
                "processes", "stride", *FIELDS, "steps", "counted", "visited", "checksum"))
            writer.writeheader()
            writer.writerows(rows)

        print("\nPer-frame median delta (candidate - HEAD):", flush=True)
        for workload in WORKLOADS:
            base_rows = [row for row in rows if row["workload"] == workload and row["variant"] == "head"]
            candidate_rows = [row for row in rows if row["workload"] == workload and row["variant"] == "candidate"]
            fields = []
            for field in FIELDS:
                base = median([int(row[field]) for row in base_rows])
                candidate = median([int(row[field]) for row in candidate_rows])
                frame_delta = (candidate - base) / int(base_rows[0]["frames"])
                percent = (candidate - base) * 100 / base if base else 0
                fields.append(f"{field}={frame_delta:+.1f} ns/frame ({percent:+.1f}%)")
            print(f"{workload}: " + ", ".join(fields), flush=True)
        print(f"Individual samples: {timing_path}", flush=True)
    finally:
        if worktree_added:
            run(["git", "worktree", "remove", "--force", worktree], cwd=ROOT)


if __name__ == "__main__":
    main()
