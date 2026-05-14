#!/usr/bin/env python3
"""Read JSON captures and emit the allocation fidelity scorecard + per-bench blocks.

Example:
    python3 -m perf_harness.alloc_fidelity_report \\
        --results-dir perf_harness/results_alloc_fidelity \\
        --scorecard-out scratch/alloc_scorecard.md
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from perf_harness.alloc_parsers import (
    JavaAllocProfile, CAllocProfile, SizeHistogram,
)
from perf_harness.alloc_fidelity import (
    compute_row, render_scorecard_table, render_fidelity_block,
)


def _load_java(path: Path) -> JavaAllocProfile:
    d = json.loads(path.read_text())
    sh = d.get("size_histogram")
    return JavaAllocProfile(
        benchmark=d["benchmark"], size=d["size"], mode=d["mode"],
        host=d["host"], jdk_version=d["jdk_version"],
        capture_wall_seconds=d["capture_wall_seconds"],
        total_alloc_count=d["total_alloc_count"],
        total_alloc_bytes=d["total_alloc_bytes"],
        peak_heap_bytes=d["peak_heap_bytes"],
        gc_count=d["gc_count"],
        size_histogram=SizeHistogram(
            le_16=sh["le_16"], r17_64=sh["17_64"], r65_256=sh["65_256"],
            r257_1024=sh["257_1024"], gt_1024=sh["gt_1024"],
        ) if sh else None,
        top_types_by_bytes=d["top_types_by_bytes"],
        jfr_gc_bytes_agreement=d["jfr_gc_bytes_agreement"],
        jfr_drop_events=d["jfr_drop_events"],
    )


def _load_c(path: Path) -> CAllocProfile:
    d = json.loads(path.read_text())
    sh = d["size_histogram"]
    return CAllocProfile(
        benchmark=d["benchmark"], size=d["size"],
        total_alloc_count=d["total_alloc_count"],
        total_alloc_bytes=d["total_alloc_bytes"],
        size_histogram=SizeHistogram(
            le_16=sh["le_16"], r17_64=sh["17_64"], r65_256=sh["65_256"],
            r257_1024=sh["257_1024"], gt_1024=sh["gt_1024"],
        ),
        peak_rss_bytes=d["peak_rss_bytes"],
    )


# Canonical order for the scorecard table
BENCHMARK_ORDER = ["xalan", "lusearch", "luindex", "sunflow", "graphchi", "biojava", "zxing"]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--results-dir", default="perf_harness/results_alloc_fidelity")
    ap.add_argument("--scorecard-out", default="scratch/alloc_scorecard.md")
    ap.add_argument("--size", default="default")
    args = ap.parse_args()

    results = Path(args.results_dir)
    rows = []
    for bench in BENCHMARK_ORDER:
        jp = results / f"{bench}_{args.size}_java.json"
        cp = results / f"{bench}_{args.size}_c.json"
        if not jp.exists() or not cp.exists():
            print(f"skipping {bench}: missing {jp.name} or {cp.name}", file=sys.stderr)
            continue
        java = _load_java(jp)
        c = _load_c(cp)
        rows.append(compute_row(java, c))

    scorecard = render_scorecard_table(rows)
    Path(args.scorecard_out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.scorecard_out).write_text(scorecard)
    print(f"Scorecard → {args.scorecard_out}")

    for r in rows:
        block_path = results / f"{r.benchmark}_{args.size}_fidelity_block.md"
        block_path.write_text(render_fidelity_block(r))
        print(f"Fidelity block → {block_path}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
