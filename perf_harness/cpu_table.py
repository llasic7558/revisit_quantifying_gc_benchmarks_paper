#!/usr/bin/env python3
"""Aggregate per-benchmark cpu_profile JSONs into one main-vs-library table.

Reads perf_harness/results_cpu_split/<bench>_<size>_cpu.json (as written by
cpu_profile.py) and emits a Markdown table and a CSV. The headline columns are
the harness-excluded workload split: how much of each benchmark's work runs in
its own driver ("main") versus the external library it drives.

    python3 -m perf_harness.cpu_table --size default
    python3 -m perf_harness.cpu_table --size default --out perf_harness/results_cpu_split/table
"""
from __future__ import annotations

import argparse
import glob
import json
from pathlib import Path

RESULTS_DIR = Path("perf_harness/results_cpu_split")
COLS = ["main", "library", "jdk"]


def load_profiles(size: str) -> list[dict]:
    profiles = []
    for f in sorted(glob.glob(str(RESULTS_DIR / f"*_{size}_cpu.json"))):
        profiles.append(json.load(open(f)))
    return profiles


def to_markdown(profiles: list[dict], size: str) -> str:
    lines = [
        f"## CPU self-time split — DaCapo Java benchmarks (`{size}`)",
        "",
        "Workload split (harness scaffolding excluded). `main` = benchmark's own "
        "driver (`org.dacapo.<name>`), `jdk` = platform classes, `library` = the "
        "external framework/library driven by the benchmark (everything that is "
        "neither driver nor JDK).",
        "",
        "| benchmark | samples | harness % | main % | library % | jdk % |",
        "|---|--:|--:|--:|--:|--:|",
    ]
    for p in profiles:
        w = p["workload_percent"]
        h = p["bucket_percent"]["harness"]
        lines.append(
            f"| {p['benchmark']} | {p['total_samples']} | {h:.1f} | "
            f"{w['main']:.1f} | {w['library']:.1f} | {w['jdk']:.1f} |"
        )
    lines += [
        "",
        "_harness % is of raw samples (DaCapo setup: input MD5, timing); it is "
        "excluded from the workload split. Sampled with JFR `jdk.ExecutionSample` "
        "on macOS — the split is OS-portable; wall-clock/RSS are not._",
    ]
    return "\n".join(lines) + "\n"


def to_csv(profiles: list[dict]) -> str:
    rows = ["benchmark,size,total_samples,harness_pct,main_pct,library_pct,jdk_pct"]
    for p in profiles:
        w = p["workload_percent"]
        rows.append(
            f"{p['benchmark']},{p['size']},{p['total_samples']},"
            f"{p['bucket_percent']['harness']:.2f},"
            f"{w['main']:.2f},{w['library']:.2f},{w['jdk']:.2f}"
        )
    return "\n".join(rows) + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description="Aggregate cpu_profile JSONs into a table.")
    ap.add_argument("--size", default="default", help="DaCapo size to aggregate")
    ap.add_argument("--out", default=None,
                    help="Path prefix for .md/.csv output (default: print md only)")
    args = ap.parse_args()

    profiles = load_profiles(args.size)
    if not profiles:
        print(f"No results found in {RESULTS_DIR} for size={args.size}")
        return 1

    md = to_markdown(profiles, args.size)
    print(md)
    if args.out:
        Path(f"{args.out}.md").write_text(md)
        Path(f"{args.out}.csv").write_text(to_csv(profiles))
        print(f"Wrote {args.out}.md and {args.out}.csv")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
