#!/usr/bin/env python3
"""Run lab4 harness benchmarks and store raw logs plus timing data.

The script measures wall-clock time of the whole harness run for levels 1 and 2
on several partition counts, and separately records traffic metrics on levels
1, 2 and 4 with a fixed number of partitions.

Usage:
    bench.py [--out DIR] [--worker PATH] [--seed N] [--runs N]
"""
from __future__ import annotations

import argparse
import csv
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def run_case(
    worker: Path,
    out_dir: Path,
    kind: str,
    level: int,
    partitions: int,
    map_workers: int,
    run: int,
    seed: int,
    timeout: float,
) -> dict:
    if kind == "timing":
        log_name = f"timing-L{level}-P{partitions}-r{run}.log"
    else:
        log_name = f"traffic-L{level}-P{partitions}.log"

    cmd = [
        str(worker),
        "--level",
        str(level),
        "--seed",
        str(seed),
        "--partitions",
        str(partitions),
        "--map-workers",
        str(map_workers),
        "--timeout",
        str(timeout),
    ]

    start = time.perf_counter()
    proc = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=timeout + 30)
    elapsed_ms = (time.perf_counter() - start) * 1000.0

    log_path = out_dir / log_name
    log_path.write_text(proc.stdout + (f"\n[stderr]\n{proc.stderr}" if proc.stderr else ""))

    if proc.returncode != 0:
        raise SystemExit(
            f"benchmark failed: level={level} partitions={partitions} "
            f"run={run} returncode={proc.returncode}\n"
            f"log: {log_path}"
        )

    return {
        "kind": kind,
        "level": level,
        "partitions": partitions,
        "map_workers": map_workers,
        "run": run,
        "elapsed_ms": round(elapsed_ms, 3),
        "log": log_name,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--out",
        type=Path,
        default=ROOT / "out" / "lab4",
    )
    parser.add_argument(
        "--worker",
        type=Path,
        default=ROOT / "lab4" / "student-cpp" / "run.sh",
    )
    parser.add_argument("--seed", type=int, default=404)
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--partitions", default="1,2,4,8")
    parser.add_argument("--traffic-partitions", type=int, default=4)
    parser.add_argument("--traffic-map-workers", type=int, default=4)
    parser.add_argument("--timeout", type=float, default=120)
    args = parser.parse_args()

    if args.runs < 1:
        parser.error("--runs must be positive")

    partitions = [int(value) for value in args.partitions.split(",") if value.strip()]
    if not partitions:
        parser.error("--partitions must contain at least one value")

    worker = args.worker.resolve()
    out_dir = args.out if args.out.is_absolute() else ROOT / args.out
    out_dir.mkdir(parents=True, exist_ok=True)

    rows: list[dict] = []

    for level in (1, 2):
        for parts in partitions:
            for run in range(1, args.runs + 1):
                row = run_case(
                    worker,
                    out_dir,
                    "timing",
                    level,
                    parts,
                    parts,
                    run,
                    args.seed,
                    args.timeout,
                )
                rows.append(row)
                print(
                    f"timing level={level} P={parts} run={run}/{args.runs}: "
                    f"{row['elapsed_ms']:.1f} ms",
                    flush=True,
                )

    for level in (1, 2, 4):
        row = run_case(
            worker,
            out_dir,
            "traffic",
            level,
            args.traffic_partitions,
            args.traffic_map_workers,
            1,
            args.seed,
            args.timeout,
        )
        rows.append(row)
        print(f"traffic level={level} P={args.traffic_partitions}: {row['elapsed_ms']:.1f} ms", flush=True)

    with (out_dir / "timings.csv").open("w", newline="") as f:
        writer = csv.DictWriter(
            f,
            fieldnames=["kind", "level", "partitions", "map_workers", "run", "elapsed_ms", "log"],
        )
        writer.writeheader()
        writer.writerows(rows)

    print(f"raw logs and timings written to {out_dir}")


if __name__ == "__main__":
    main()
