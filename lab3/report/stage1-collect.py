#!/usr/bin/env python3
"""Collect lab3 stage1 benchmark output into tidy CSV files for gnuplot.

Reads the stdout files (Q... lines) and the stderr logs (RUN/STATS lines)
produced by `lab3_stage1 --warmup .. --repeat .. --stats`.

Usage:
    stage1-collect.py [--input DIR] [--out DIR]

The default input is <repo>/out/lab3-stage1, the default output is the
directory of this script.
"""

from __future__ import annotations

import argparse
import csv
import re
import statistics
from collections import defaultdict
from pathlib import Path

STDOUT_RE = re.compile(r"^Q(\d+) .* count=(\d+) ms=(\d+)$")
RUN_RE = re.compile(r"^RUN Q(\d+) run=(\d+) ms=(\d+)$")
STATS_RE = re.compile(r"^STATS Q(\d+) impl=(\S+) threads=(\d+) threshold=(\d+) work=(\d+)$")
THREAD_RE = re.compile(r"^\s+thread (\d+) routes=(\d+) ns=(\d+)$")
FILE_RE = re.compile(r"^([A-Za-z0-9_]+)-t(\d+)-thr(\d+)\.(txt|log)$")

# Queries used on the plots (Q1/Q2/Q6 heavy, Q11 light).
PLOT_QUERIES = [1, 2, 6, 11]


def median(values: list[int]) -> int:
    return int(statistics.median(values))


def parse(input_dir: Path):
    runs: dict[tuple[str, int, int, int], list[int]] = defaultdict(list)
    counts: dict[tuple[str, int, int, int], int] = {}
    stats: dict[tuple[str, int, int, int], list[tuple[int, int, int]]] = {}
    stdout_ms: dict[tuple[str, int, int, int], int] = {}

    for path in sorted(input_dir.glob("*")):
        match = FILE_RE.match(path.name)
        if not match:
            continue

        impl = match.group(1)
        threads = int(match.group(2))
        threshold = int(match.group(3))

        if match.group(4) == "txt":
            for line in path.read_text().splitlines():
                m = STDOUT_RE.match(line)
                if m:
                    key = (impl, threads, threshold, int(m.group(1)))
                    counts[key] = int(m.group(2))
                    stdout_ms[key] = int(m.group(3))
        else:
            current = None
            for line in path.read_text().splitlines():
                m = RUN_RE.match(line)
                if m:
                    key = (impl, threads, threshold, int(m.group(1)))
                    runs[key].append(int(m.group(3)))
                    continue

                m = STATS_RE.match(line)
                if m:
                    current = (impl, threads, threshold, int(m.group(1)))
                    stats.setdefault(current, [])
                    continue

                m = THREAD_RE.match(line)
                if m and current is not None:
                    stats[current].append((int(m.group(1)), int(m.group(2)), int(m.group(3))))

    # Older output without RUN lines: fall back to the ms= from stdout.
    for key, ms in stdout_ms.items():
        if key not in runs:
            runs[key].append(ms)

    medians = {key: median(values) for key, values in runs.items()}

    return runs, counts, medians, stats


def write_csv(path: Path, header: list[str], rows: list[list]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        writer.writerows(rows)


def write_median(out: Path, medians) -> None:
    rows = [
        [impl, threads, threshold, query, ms]
        for (impl, threads, threshold, query), ms in sorted(medians.items())
    ]
    write_csv(out / "stage1-median.csv", ["impl", "threads", "threshold", "query", "median_ms"], rows)


def write_speedup(out: Path, medians) -> None:
    for query in PLOT_QUERIES:
        baseline = medians.get(("seq", 1, 1, query))
        if baseline is None or baseline == 0:
            continue

        thread_values = sorted(
            {
                threads
                for (impl, threads, threshold, q) in medians
                if q == query and threshold == 1 and impl in ("th", "tbb")
            }
        )
        if not thread_values:
            continue

        rows = []
        for threads in thread_values:
            row: list = [threads]
            for impl in ("th", "tbb"):
                ms = medians.get((impl, threads, 1, query))
                row.append(round(baseline / ms, 4) if ms else "")
            rows.append(row)

        write_csv(out / f"stage1-speedup-Q{query}.csv", ["threads", "th", "tbb"], rows)


def write_threshold(out: Path, medians) -> None:
    for query in PLOT_QUERIES:
        thread_values = sorted(
            {
                threshold
                for (impl, threads, threshold, q) in medians
                if q == query and threads == 8 and impl in ("th", "tbb")
            }
        )
        if not thread_values:
            continue

        rows = []
        for threshold in thread_values:
            row: list = [threshold]
            for impl in ("th", "tbb"):
                row.append(medians.get((impl, 8, threshold, query), ""))
            rows.append(row)

        write_csv(out / f"stage1-threshold-Q{query}.csv", ["threshold", "th", "tbb"], rows)


def write_threads(out: Path, stats) -> None:
    for query in PLOT_QUERIES:
        th = stats.get(("th", 8, 1, query))
        tbb = stats.get(("tbb", 8, 1, query))
        if not th and not tbb:
            continue

        size = max(len(th or []), len(tbb or []))
        th_map = {thread: (routes, nanos) for thread, routes, nanos in (th or [])}
        tbb_map = {thread: (routes, nanos) for thread, routes, nanos in (tbb or [])}

        rows = []
        for thread in range(size):
            th_routes, th_nanos = th_map.get(thread, ("", ""))
            tbb_routes, tbb_nanos = tbb_map.get(thread, ("", ""))
            rows.append([thread, th_routes, tbb_routes, th_nanos, tbb_nanos])

        write_csv(
            out / f"stage1-threads-Q{query}.csv",
            ["thread", "routes_th", "routes_tbb", "ns_th", "ns_tbb"],
            rows,
        )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--input",
        type=Path,
        default=Path(__file__).resolve().parents[2] / "out" / "lab3-stage1",
    )
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()

    if not args.input.is_dir():
        raise SystemExit(f"input directory not found: {args.input}")

    runs, counts, medians, stats = parse(args.input)

    if not medians:
        raise SystemExit(f"no benchmark results found in {args.input}")

    data = args.out / "data"
    write_median(data, medians)
    write_speedup(data, medians)
    write_threshold(data, medians)
    write_threads(data, stats)

    print(f"collected {len(medians)} (impl, threads, threshold, query) records from {args.input}")
    print(f"CSV written to {data}")


if __name__ == "__main__":
    main()
