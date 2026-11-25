"""Compare three Release benchmark binaries built from the same benchmark source."""

import argparse
import csv
import io
import itertools
import os
import platform
import statistics
import subprocess
import time
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pre_next", type=Path)
    parser.add_argument("current", type=Path)
    parser.add_argument("optimized", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--shader", type=Path)
    parser.add_argument("--gpu-modes-only", action="store_true",
                        help="skip standalone CPU mode when mixed mode includes it")
    parser.add_argument("--layout-only", action="store_true")
    parser.add_argument("--raw", action="store_true", help="save ordered per-sample timings")
    parser.add_argument("--rounds", type=int, default=6)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error("--rounds must be positive")
    if args.gpu_modes_only and not args.shader:
        parser.error("--gpu-modes-only requires --shader")

    binaries = {
        "pre_next": args.pre_next.resolve(),
        "current": args.current.resolve(),
        "optimized": args.optimized.resolve(),
    }
    modes = {"cpu": []}
    if args.layout_only:
        if args.shader:
            parser.error("--layout-only and --shader are mutually exclusive")
        modes = {"layout": ["--layout"]}
    elif args.shader:
        shader = str(args.shader.resolve())
        if args.gpu_modes_only:
            modes.clear()
        modes.update(gpu=["--gpu", shader], mixed=["--mixed", shader])

    args.output.mkdir(parents=True, exist_ok=True)
    stages = list(binaries)
    orders = [order[i:] + order[:i] for order in (stages, stages[::-1]) for i in range(len(stages))]
    results = []
    with (args.output / "environment.txt").open("w", encoding="utf-8") as log:
        print(platform.platform(), platform.processor(), file=log, flush=True)
        for index in range(args.rounds):
            for mode, extra in modes.items():
                for stage in orders[index % len(orders)]:
                    prefix = args.output / f"{mode}-{index + 1}-{stage}"
                    command = [str(binaries[stage]), *extra]
                    start = time.monotonic()
                    env = os.environ.copy()
                    if args.raw:
                        env["AURELIA_BENCH_RAW"] = str(prefix.with_suffix(".samples.csv").resolve())
                    run = subprocess.run(command, capture_output=True, text=True, env=env)
                    elapsed = time.monotonic() - start
                    prefix.with_suffix(".csv").write_text(run.stdout, encoding="utf-8")
                    prefix.with_suffix(".txt").write_text(run.stderr, encoding="utf-8")
                    print(mode, index + 1, stage, f"{elapsed:.3f}s", command,
                          file=log, flush=True)
                    run.check_returncode()
                    for row in csv.DictReader(io.StringIO(run.stdout)):
                        results.append({"mode": mode, "round": index + 1, "stage": stage, **row})

    with (args.output / "runs.csv").open("w", encoding="utf-8", newline="") as output:
        writer = csv.DictWriter(output, fieldnames=list(results[0]))
        writer.writeheader()
        writer.writerows(results)
    group_fields = ("mode", "scenario", "stage")
    metrics = [field for field in results[0] if field not in (*group_fields, "round")]
    key = lambda row: tuple(row[field] for field in group_fields)
    with (args.output / "summary.csv").open("w", encoding="utf-8", newline="") as output:
        writer = csv.writer(output)
        writer.writerow((*group_fields, "runs", *metrics, "median_min_us", "median_max_us"))
        for group, rows in itertools.groupby(sorted(results, key=key), key=key):
            rows = list(rows)
            medians = [float(row["median_us"]) for row in rows]
            writer.writerow((*group, len(rows),
                             *(statistics.median(float(row[m]) for row in rows) for m in metrics),
                             min(medians), max(medians)))


if __name__ == "__main__":
    main()
