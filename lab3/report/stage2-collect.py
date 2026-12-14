#!/usr/bin/env python3
"""Collect stage 2 harness output into CSV files for gnuplot.

The raw files are produced by the `lab3_2_measure` recipe in lab3/lab3.just:

    out/lab3-stage2/<label>-r<rate>.txt

Each .txt contains the harness header and one or more result rows. The label is
either "blocking-pool128", "blocking-pool256", "async", etc.

Usage:
    stage2-collect.py [--input DIR] [--out DIR]

The default input is <repo>/out/lab3-stage2, the default output is the directory
of this script.
"""

from __future__ import annotations

import argparse
import csv
import re
from pathlib import Path

FILE_RE = re.compile(r"^(?P<label>.+)-r(?P<rate>[0-9.]+)\.txt$")
STATUSES = {"HOLDS", "fails"}
COLORS = [
    "#1f77b4",
    "#d62728",
    "#2ca02c",
    "#9467bd",
    "#8c564b",
    "#e377c2",
    "#7f7f7f",
    "#bcbd22",
]


def rate_str(value: float) -> str:
    return str(int(value)) if value.is_integer() else f"{value:g}"


def parse_result(line: str) -> dict | None:
    parts = line.split()
    if len(parts) != 15 or parts[-1] not in STATUSES:
        return None

    try:
        return {
            "rate": float(parts[0]),
            "n": int(parts[1]),
            "p50": float(parts[2]),
            "p99": float(parts[3]),
            "max": float(parts[4]),
            "late": float(parts[5]),
            "partial": float(parts[6]),
            "answered": float(parts[7]),
            "wrong": int(parts[8]),
            "orphans": int(parts[9]),
            "limit": int(parts[10]),
            "req_per_search": float(parts[11]),
            "threads": int(parts[12]),
            "rss_mb": int(parts[13]),
            "status": parts[14],
        }
    except ValueError:
        return None


def label_key(label: str) -> tuple[int, str]:
    # Keep blocking pool variants together and put async last on the plots.
    if label.startswith("blocking"):
        return (0, label)
    if label == "async":
        return (1, label)
    return (2, label)


def parse(input_dir: Path) -> dict[tuple[str, float], dict]:
    rows: dict[tuple[str, float], dict] = {}
    for path in sorted(input_dir.glob("*.txt")):
        match = FILE_RE.match(path.name)
        if not match:
            continue

        label = match.group("label")
        for line in path.read_text().splitlines():
            row = parse_result(line)
            if row is None:
                continue
            row["label"] = label
            rows[(label, row["rate"])] = row
    return rows


def write_csv(path: Path, header: list[str], rows: list[list]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        writer.writerows(rows)


def write_all(out: Path, rows: dict[tuple[str, float], dict]) -> None:
    ordered = sorted(rows.values(), key=lambda r: (r["label"], r["rate"]))
    write_csv(
        out / "data" / "stage2-runs.csv",
        [
            "label",
            "rate",
            "n",
            "p50_ms",
            "p99_ms",
            "max_ms",
            "late_pct",
            "partial_pct",
            "answered_pct",
            "wrong",
            "orphans",
            "limit",
            "req_per_search",
            "threads",
            "rss_mb",
            "status",
        ],
        [
            [
                r["label"],
                rate_str(r["rate"]),
                r["n"],
                r["p50"],
                r["p99"],
                r["max"],
                r["late"],
                r["partial"],
                r["answered"],
                r["wrong"],
                r["orphans"],
                r["limit"],
                r["req_per_search"],
                r["threads"],
                r["rss_mb"],
                r["status"],
            ]
            for r in ordered
        ],
    )


def write_wide(out: Path, rows: dict[tuple[str, float], dict]) -> tuple[list[str], list[dict]]:
    labels = sorted({label for label, _ in rows}, key=label_key)
    rates = sorted({rate for _, rate in rows})
    by_key = rows

    for name, key in (("stage2-p99.csv", "p99"), ("stage2-answered.csv", "answered")):
        matrix = []
        for rate in rates:
            line = [rate_str(rate)]
            for label in labels:
                row = by_key.get((label, rate))
                line.append(row[key] if row else "")
            matrix.append(line)
        write_csv(out / "data" / name, ["rate", *labels], matrix)

    first_fail = []
    for label in labels:
        label_rows = sorted((r for (l, _), r in rows.items() if l == label), key=lambda r: r["rate"])
        fail = next((r for r in label_rows if r["status"] == "fails"), None)
        if fail:
            first_fail.append(fail)
    write_csv(
        out / "data" / "stage2-first-fail.csv",
        ["label", "rate", "p99_ms", "answered_pct", "partial_pct", "late_pct", "wrong", "orphans", "limit"],
        [
            [
                r["label"],
                rate_str(r["rate"]),
                r["p99"],
                r["answered"],
                r["partial"],
                r["late"],
                r["wrong"],
                r["orphans"],
                r["limit"],
            ]
            for r in first_fail
        ],
    )

    return labels, first_fail


def write_gnuplot_includes(out: Path, labels: list[str], first_fail: list[dict]) -> None:
    colors = " ".join(COLORS[i % len(COLORS)] for i in range(len(labels)))
    (out / "data" / "stage2-configs.inc").write_text(f"LABELS = '{' '.join(labels)}'\n" f"COLORS = '{colors}'\n")

    p99_lines = ["# Vertical lines at the first failing rate."]
    answered_lines = ["# Vertical lines and labels at the first failing rate."]
    for i, row in enumerate(first_fail):
        color = COLORS[labels.index(row["label"]) % len(COLORS)]
        rate = rate_str(row["rate"])
        p99_lines.append(f"set arrow from {rate}, graph 0 to {rate}, graph 1 nohead dt 2 lw 1 lc rgb '{color}'")
        answered_lines.append(f"set arrow from {rate}, graph 0 to {rate}, graph 1 nohead dt 2 lw 1 lc rgb '{color}'")
        y = max(0.10, 0.86 - 0.10 * i)
        # Put the text to the left of the vertical line so the line does not cross it.
        answered_lines.append(
            f"set label \"{row['label']}: fails at {rate}\" at {rate}, graph {y:.2f} "
            f"right offset -2,0 font ',9' tc rgb '{color}'"
        )

    (out / "data" / "stage2-fails-p99.inc").write_text("\n".join(p99_lines) + "\n")
    (out / "data" / "stage2-fails-answered.inc").write_text("\n".join(answered_lines) + "\n")


def write_summary(out: Path, labels: list[str], first_fail: list[dict], rows: dict) -> None:
    fails = {r["label"]: r for r in first_fail}
    lines = [
        "# Stage 2 summary",
        "",
        "| config | measured rates | first fails | p99 at fail | answered at fail | late at fail |",
        "| --- | ---: | ---: | ---: | ---: | ---: |",
    ]
    for label in labels:
        measured = sorted(r["rate"] for (l, _), r in rows.items() if l == label)
        fail = fails.get(label)
        lines.append(
            f"| {label} | {len(measured)} | {rate_str(fail['rate']) if fail else '-'} | "
            f"{fail['p99'] if fail else '-'} | {fail['answered'] if fail else '-'} | "
            f"{fail['late'] if fail else '-'} |"
        )
    (out / "stage2-summary.md").write_text("\n".join(lines) + "\n")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--input",
        type=Path,
        default=Path(__file__).resolve().parents[2] / "out" / "lab3-stage2",
    )
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()

    if not args.input.is_dir():
        raise SystemExit(f"input directory not found: {args.input}")

    rows = parse(args.input)
    if not rows:
        raise SystemExit(f"no stage 2 results found in {args.input}")

    (args.out / "data").mkdir(parents=True, exist_ok=True)
    (args.out / "img").mkdir(parents=True, exist_ok=True)
    write_all(args.out, rows)
    labels, first_fail = write_wide(args.out, rows)
    write_gnuplot_includes(args.out, labels, first_fail)
    write_summary(args.out, labels, first_fail, rows)

    print(f"collected {len(rows)} (label, rate) records from {args.input}")
    for row in first_fail:
        print(
            f"  first fails: {row['label']} at rate {rate_str(row['rate'])} "
            f"(p99={row['p99']} ms, answered={row['answered']}%, late={row['late']}%)"
        )
    print(f"CSV and gnuplot includes written to {args.out / 'data'}")


if __name__ == "__main__":
    main()
