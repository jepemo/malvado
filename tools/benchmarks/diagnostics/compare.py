#!/usr/bin/env python3
"""Compare a baseline and diagnostics-enabled installed C SDK."""

import argparse
from pathlib import Path
import re
import statistics
import subprocess
import tempfile


HERE = Path(__file__).resolve().parent
RESULT = re.compile(r"actors=(\d+) ticks=(\d+) ns=(\d+)")


def build(sdk: Path, destination: Path, diagnostics: bool) -> Path:
    args = ["cmake", "-S", str(HERE), "-B", str(destination),
            "-DCMAKE_BUILD_TYPE=Release", f"-DMALVADO_SDK_ROOT={sdk}",
            f"-DCMAKE_PREFIX_PATH={sdk}",
            f"-DMALVADO_DIAGNOSTICS={'ON' if diagnostics else 'OFF'}"]
    subprocess.run(args, check=True)
    subprocess.run(["cmake", "--build", str(destination), "--config", "Release"], check=True)
    executable = destination / "diagnostics-benchmark"
    if not executable.exists():
        executable = destination / "Release" / "diagnostics-benchmark.exe"
    return executable


def measure(executable: Path, mode: str) -> int:
    output = subprocess.run([str(executable), mode], check=True, text=True,
                            capture_output=True).stdout.strip()
    match = RESULT.fullmatch(output)
    if not match or match.group(1) != "128" or match.group(2) != "2000":
        raise RuntimeError(f"unexpected benchmark output: {output}")
    return int(match.group(3))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-sdk", type=Path, required=True,
                        help="installed SDK built from main")
    parser.add_argument("--feature-sdk", type=Path, required=True,
                        help="installed SDK built from the feature tree")
    parser.add_argument("--rounds", type=int, default=7)
    args = parser.parse_args()
    if args.rounds < 3:
        parser.error("use at least three rounds")
    with tempfile.TemporaryDirectory(prefix="malvado-diagnostics-bench-") as temp:
        base = Path(temp)
        executables = {
            "baseline": build(args.baseline_sdk.resolve(), base / "baseline", False),
            "feature": build(args.feature_sdk.resolve(), base / "feature", True),
        }
        samples = {(sdk, mode): [] for sdk in executables
                   for mode in ("workload", "filtered")}
        # Alternate order to reduce systematic start-of-run effects.
        for round_index in range(args.rounds):
            order = [("baseline", "workload"), ("feature", "workload"),
                     ("baseline", "filtered"), ("feature", "filtered")]
            if round_index % 2:
                order.reverse()
            for sdk, mode in order:
                samples[(sdk, mode)].append(measure(executables[sdk], mode))
        medians = {key: statistics.median(values) for key, values in samples.items()}
        for sdk in ("baseline", "feature"):
            print(f"{sdk:8} scheduler+resources={medians[(sdk, 'workload')]:.0f} ns"
                  f" filtered-log={medians[(sdk, 'filtered')]:.0f} ns")
        workload_change = (medians[("feature", "workload")] /
                           medians[("baseline", "workload")] - 1) * 100
        log_change = (medians[("feature", "filtered")] /
                      medians[("baseline", "filtered")] - 1) * 100
        print("feature scheduler/resource change: "
              f"{workload_change:+.1f}%")
        print("feature filtered log vs baseline filter: "
              f"{log_change:+.1f}%")


if __name__ == "__main__":
    main()
