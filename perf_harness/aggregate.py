"""Aggregate raw.jsonl into long-format summary.csv with median + MAD."""
from __future__ import annotations

import csv
import json
import re
import statistics
from collections import defaultdict
from pathlib import Path

from perf_harness.result_validation import is_effective_ok
from perf_harness.trial_loop import median_mad


_DACAPO_PASSED_RE = re.compile(r"PASSED in (\d+) msec")


def load_jsonl(path: Path) -> list[dict]:
    rows: list[dict] = []
    with open(path) as f:
        for line in f:
            line = line.strip()
            if line:
                rows.append(json.loads(line))
    return rows


def _extract_dacapo_iter_seconds(row: dict) -> float | None:
    """Extract DaCapo's self-reported iteration time from stdout/stderr or row field.

    Reads (in priority order):
      1. row["dacapo_iter_seconds"]    (current schema)
      2. row["dacapo_internal_seconds"] (legacy schema in pre-2026-04 bundles)
      3. PASSED-in-Nmsec regex over stdout/stderr tails
    """
    for key in ("dacapo_iter_seconds", "dacapo_internal_seconds"):
        if row.get(key) is not None:
            return row[key]
    for field in ("stdout_tail", "stderr_tail"):
        text = row.get(field, "")
        if m := _DACAPO_PASSED_RE.search(text):
            return int(m.group(1)) / 1000.0
    return None


def _extract_metrics(row: dict) -> dict[str, float | None]:
    out: dict[str, float | None] = {
        "wall_seconds": row.get("wall_seconds"),
        "perf_task_clock_seconds": row.get("perf_task_clock_seconds"),
        "peak_rss_kb": row.get("peak_rss_kb"),
    }
    # For Java runs, extract DaCapo's self-reported iteration time
    # (excludes JVM startup + harness overhead)
    dacapo_iter = _extract_dacapo_iter_seconds(row)
    if dacapo_iter is not None:
        out["dacapo_iter_seconds"] = dacapo_iter
        out["jvm_overhead_seconds"] = (row.get("wall_seconds") or 0) - dacapo_iter
    perf = row.get("perf_metrics") or {}
    for event, m in perf.items():
        out[f"perf.{event}"] = m.get("value") if isinstance(m, dict) else None
    return out


def aggregate(rows: list[dict]) -> list[dict]:
    grouped: dict[tuple[str, str, str], list[float | None]] = defaultdict(list)
    for row in rows:
        if row.get("dropped"):
            continue
        if not is_effective_ok(row):
            continue
        bench = row["benchmark"]
        config = row["config"]
        for metric, value in _extract_metrics(row).items():
            grouped[(bench, config, metric)].append(value)

    summary: list[dict] = []
    for (bench, config, metric), values in sorted(grouped.items()):
        med, mad = median_mad(values)
        clean = [v for v in values if v is not None]
        summary.append({
            "benchmark": bench,
            "config": config,
            "metric": metric,
            "n_trials": len(clean),
            "median": med,
            "mad": mad,
            "min": min(clean) if clean else None,
            "max": max(clean) if clean else None,
            "mean": statistics.mean(clean) if clean else None,
            "stdev": statistics.stdev(clean) if len(clean) >= 2 else None,
        })
    return summary


def write_summary_csv(summary: list[dict], path: Path) -> None:
    if not summary:
        Path(path).write_text("")
        return
    fieldnames = list(summary[0].keys())
    with open(path, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for row in summary:
            writer.writerow(row)


def main() -> int:
    import argparse
    p = argparse.ArgumentParser()
    p.add_argument("results_dir", type=Path)
    args = p.parse_args()
    raw = args.results_dir / "raw.jsonl"
    if not raw.exists():
        print(f"No raw.jsonl in {args.results_dir}", file=__import__("sys").stderr)
        return 1
    rows = load_jsonl(raw)
    summary = aggregate(rows)
    out = args.results_dir / "summary.csv"
    write_summary_csv(summary, out)
    print(f"Wrote {len(summary)} rows to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
