#!/usr/bin/env python3
"""Collect lab4 benchmark logs into CSV files and report for gnuplot.

The raw files are produced by the `run_lab4_bench` recipe in lab4/lab4.just:

    out/lab4/timings.csv
    out/lab4/timing-L<level>-P<partitions>-r<run>.log
    out/lab4/traffic-L<level>-P<partitions>.log

Usage:
    lab4-collect.py [--input DIR] [--out DIR]

The default input is <repo>/out/lab4, the default output is the directory of
this script.
"""
from __future__ import annotations

import argparse
import csv
import re
import statistics
from collections import defaultdict
from pathlib import Path

REPORT_RE = re.compile(
    r"PAID=(\d+)\s+shuffle=(\d+)\s+.*?"
    r"DLQ=(\d+)\s+\(уникальных\s+(\d+)\)\s+повторных выдач=(\d+)"
)


def parse_log(path: Path) -> dict:
    text = path.read_text()
    match = REPORT_RE.search(text)
    if match is None:
        raise SystemExit(f"cannot find harness metrics in {path}")
    if "PASS" not in text:
        raise SystemExit(f"benchmark did not pass in {path}")

    return {
        "paid": int(match.group(1)),
        "shuffle": int(match.group(2)),
        "dlq": int(match.group(3)),
        "unique_dlq": int(match.group(4)),
        "redeliveries": int(match.group(5)),
    }


def write_csv(path: Path, header: list[str], rows: list[list]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        writer.writerows(rows)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--input",
        type=Path,
        default=Path(__file__).resolve().parents[2] / "out" / "lab4",
    )
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parent)
    args = parser.parse_args()

    if not args.input.is_dir():
        raise SystemExit(f"input directory not found: {args.input}")

    timings_path = args.input / "timings.csv"
    if not timings_path.is_file():
        raise SystemExit(f"timings file not found: {timings_path}")

    with timings_path.open(newline="") as f:
        raw_rows = list(csv.DictReader(f))
    if not raw_rows:
        raise SystemExit(f"no benchmark rows in {timings_path}")

    run_rows: list[dict] = []
    grouped: dict[tuple[int, int], list[float]] = defaultdict(list)
    traffic: dict[int, dict] = {}

    for raw in raw_rows:
        log_path = args.input / raw["log"]
        metrics = parse_log(log_path)
        row = {
            "kind": raw["kind"],
            "level": int(raw["level"]),
            "partitions": int(raw["partitions"]),
            "map_workers": int(raw["map_workers"]),
            "run": int(raw["run"]),
            "elapsed_ms": float(raw["elapsed_ms"]),
            **metrics,
        }
        if row["kind"] == "timing":
            grouped[(row["level"], row["partitions"])].append(row["elapsed_ms"])
            run_rows.append(row)
        elif row["kind"] == "traffic":
            traffic[row["level"]] = row

    levels = sorted({level for level, _ in grouped})
    partitions = sorted({parts for _, parts in grouped})

    write_csv(
        args.out / "data" / "scalability-runs.csv",
        [
            "level",
            "partitions",
            "map_workers",
            "run",
            "elapsed_ms",
            "shuffle",
            "dlq",
            "unique_dlq",
            "redeliveries",
        ],
        [
            [
                row["level"],
                row["partitions"],
                row["map_workers"],
                row["run"],
                f"{row['elapsed_ms']:.3f}",
                row["shuffle"],
                row["dlq"],
                row["unique_dlq"],
                row["redeliveries"],
            ]
            for row in run_rows
        ],
    )

    summary_rows: list[list] = []
    means: dict[tuple[int, int], float] = {}
    for level in levels:
        for parts in partitions:
            values = grouped.get((level, parts), [])
            if not values:
                continue
            mean = statistics.fmean(values)
            means[(level, parts)] = mean
            summary_rows.append(
                [
                    level,
                    parts,
                    len(values),
                    f"{mean:.2f}",
                    f"{statistics.median(values):.2f}",
                    f"{min(values):.2f}",
                    f"{max(values):.2f}",
                ]
            )

    write_csv(
        args.out / "data" / "scalability-summary.csv",
        ["level", "partitions", "runs", "mean_ms", "median_ms", "min_ms", "max_ms"],
        summary_rows,
    )

    scalability_rows = []
    for parts in partitions:
        row = [parts]
        for level in (1, 2):
            mean = means.get((level, parts))
            row.append(f"{mean:.2f}" if mean is not None else "")
        scalability_rows.append(row)
    write_csv(args.out / "data" / "scalability.csv", ["partitions", "level1_ms", "level2_ms"], scalability_rows)

    traffic_rows = []
    for level in sorted(traffic):
        row = traffic[level]
        traffic_rows.append(
            [
                level,
                f"Level {level}",
                row["shuffle"],
                row["dlq"],
                row["unique_dlq"],
                row["redeliveries"],
                f"{row['elapsed_ms']:.3f}",
            ]
        )
    write_csv(
        args.out / "data" / "traffic.csv",
        ["level", "label", "shuffle", "dlq", "unique_dlq", "redeliveries", "elapsed_ms"],
        traffic_rows,
    )

    write_report(args.out, levels, partitions, grouped, means, traffic)

    print(f"collected {len(run_rows)} timing runs and {len(traffic)} traffic runs from {args.input}")
    print(f"CSV and report written to {args.out}")


def write_report(
    out: Path,
    levels: list[int],
    partitions: list[int],
    grouped: dict[tuple[int, int], list[float]],
    means: dict[tuple[int, int], float],
    traffic: dict[int, dict],
) -> None:
    lines = [
        "# Лабораторная работа №4 — отчёт",
        "",
        "Реализация на C++: `lab4/student-cpp/src/student_worker.cpp`.",
        "",
        "## Методика замеров",
        "",
        "- `seed=404`, три независимых запуска на каждую точку, в таблице — среднее время;",
        "- Level 1 и Level 2, `P = 1, 2, 4, 8`, при этом `--map-workers` равен `P`;",
        "- время — полное время работы стенда `harness.py` вместе с запуском воркера (замер снаружи через `time.perf_counter()`);",
        "- трафик `shuffle` и DLQ снят на одинаковых параметрах `P=4`, `map-workers=4` для уровней 1, 2 и 4.",
        "",
        "## 1. Масштабируемость от числа партиций",
        "",
        "![Масштабируемость](img/scalability.png)",
        "",
        "| P | Level 1, мс | Level 2, мс | Во сколько раз Level 2 быстрее |",
        "| --: | --: | --: | --: |",
    ]

    ratios: list[float] = []
    for parts in partitions:
        level1 = means.get((1, parts))
        level2 = means.get((2, parts))
        if level1 is None or level2 is None:
            continue
        ratio = level1 / level2 if level2 else 0.0
        ratios.append(ratio)
        lines.append(f"| {parts} | {level1:.1f} | {level2:.1f} | {ratio:.2f}× |")

    if ratios:
        lines.append("")
        lines.append(
            f"На всех измеренных точках Level 2 быстрее Level 1: выигрыш составляет "
            f"от {min(ratios):.2f}× до {max(ratios):.2f}×. При росте P время не уменьшается "
            f"пропорционально числу партиций. Часть работы последовательна: все команды проходят "
            f"через один процесс брокера `harness.py`, где обработка команд защищена общим мьютексом, "
            f"а каждый `append`, `ack`, `read` и `commit` — это отдельный сетевой запрос. На Level 1 "
            f"доминируют десятки тысяч вызовов `append`, поэтому увеличение P почти не помогает; "
            f"на Level 2 Combiner сокращает их число, и всё большую долю занимают фиксированные "
            f"накладные расходы запуска и последовательная работа брокера. Закон Амдала ограничивает "
            f"ускорение именно этой последовательной частью."
        )
        if partitions:
            first = means.get((1, partitions[0]))
            last = means.get((1, partitions[-1]))
            if first is not None and last is not None and last >= first:
                lines.append("")
                lines.append(
                    f"На Level 1 при P={partitions[-1]} время даже не меньше, чем при P={partitions[0]} "
                    f"({last:.1f} против {first:.1f} мс): дополнительные потоки конкурируют за один "
                    f"последовательный брокер и добавляют накладные расходы, но не увеличивают число "
                    f"реально работающих партиций."
                )
        lines += [
            "",
            "Кроме того, в датасете всего 8 категорий, и все записи одной категории обязаны попадать "
            "в одну партицию — при P > 8 часть Reduce-воркеров гарантированно остаётся без данных, "
            "поэтому дальнейшего ускорения нет.",
        ]

    lines += [
        "",
        "## 2. Сетевой трафик журнала shuffle",
        "",
        "![Сетевой трафик](img/traffic.png)",
        "",
        "| Уровень | Записей в shuffle | DLQ | Уникальных DLQ | Повторных выдач |",
        "| --- | --: | --: | --: | --: |",
    ]
    for level in sorted(traffic):
        row = traffic[level]
        lines.append(
            f"| Level {level} | {row['shuffle']} | {row['dlq']} | "
            f"{row['unique_dlq']} | {row['redeliveries']} |"
        )

    level1 = traffic.get(1, {}).get("shuffle")
    level2 = traffic.get(2, {}).get("shuffle")
    level4 = traffic.get(4, {}).get("shuffle")

    if level1 and level2:
        lines += [
            "",
            f"Combiner на Level 2 сократил журнал `shuffle` с {level1} до {level2} записей, "
            f"то есть в {level1 / level2:.2f} раза: вместо отдельного `append` на каждый "
            f"`PAID`-заказ отправляется не более одной записи на категорию в пачке.",
        ]

    if level2 is not None and level4 is not None:
        lines += [
            "",
            f"На Level 4 записей чуть больше, чем на Level 2: {level4} против {level2} "
            f"(+{level4 - level2}). При обрыве связи после части `append` или после `ack` пачка "
            f"выдаётся повторно, и её записи попадают в журнал ещё раз. Итоговые суммы при этом "
            f"совпадают копейка в копейку: `reduce` на Level 4 хранит множество уже учтённых "
            f"ключей `chunk.id:category` и пропускает повторные записи, но всё равно продвигает "
            f"offset и коммитит прогресс.",
        ]

    lines += [
        "",
        "## Вывод",
        "",
        "Combiner на Level 2 радикально сокращает сетевой трафик и время работы конвейера, "
        "а дедупликация по детерминированному ключу в `reduce` позволяет сохранить точные суммы "
        "при повторной доставке пачек на Level 4.",
        "",
    ]

    (out / "lab4-report.md").write_text("\n".join(lines))


if __name__ == "__main__":
    main()
