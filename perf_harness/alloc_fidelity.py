"""Ratios, thresholds, sanity gates, and markdown rendering for allocation fidelity.

See docs/superpowers/specs/2026-04-22-allocation-fidelity-validation-design.md
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Optional

from perf_harness.alloc_parsers import JavaAllocProfile, CAllocProfile


# Thresholds per spec Q7: |log2(ratio)| bands
MATCHED_LOG2 = 1.0           # 0.5x .. 2x
NOTED_LOG2 = math.log2(5.0)  # 2x .. 5x (and 0.2x .. 0.5x)


def classify_ratio(ratio: float) -> str:
    """matched | noted | flagged, per spec Q7."""
    if ratio <= 0:
        return "flagged"
    abs_log2 = abs(math.log2(ratio))
    if abs_log2 <= MATCHED_LOG2:
        return "matched"
    if abs_log2 <= NOTED_LOG2:
        return "noted"
    return "flagged"


_VERDICT_RANK = {"matched": 0, "noted": 1, "flagged": 2}
_RANK_VERDICT = {v: k for k, v in _VERDICT_RANK.items()}


@dataclass
class AllocRatioRow:
    benchmark: str
    mode: str  # "exact" or "aggregate"
    count_ratio: Optional[float]
    byte_ratio: float
    rss_ratio: float
    count_verdict: Optional[str]
    byte_verdict: str
    rss_verdict: str
    overall_verdict: str     # worst of the above
    verdict_suffix: str      # e.g. "RSS flag" if RSS is the worst dimension
    java: JavaAllocProfile
    c: CAllocProfile


def compute_row(java: JavaAllocProfile, c: CAllocProfile) -> AllocRatioRow:
    byte_ratio = java.total_alloc_bytes / c.total_alloc_bytes
    rss_ratio = java.peak_heap_bytes / c.peak_rss_bytes
    byte_verdict = classify_ratio(byte_ratio)
    rss_verdict = classify_ratio(rss_ratio)

    count_ratio: Optional[float] = None
    count_verdict: Optional[str] = None
    if java.total_alloc_count is not None:
        count_ratio = java.total_alloc_count / c.total_alloc_count
        count_verdict = classify_ratio(count_ratio)

    verdicts = [v for v in (count_verdict, byte_verdict, rss_verdict) if v is not None]
    worst_rank = max(_VERDICT_RANK[v] for v in verdicts)
    overall = _RANK_VERDICT[worst_rank]

    # Identify suffix: which dimension reached the worst rank
    suffix_bits = []
    if count_verdict is not None and _VERDICT_RANK[count_verdict] == worst_rank:
        suffix_bits.append("count")
    if _VERDICT_RANK[byte_verdict] == worst_rank:
        suffix_bits.append("bytes")
    if _VERDICT_RANK[rss_verdict] == worst_rank:
        suffix_bits.append("RSS")
    if overall == "matched":
        verdict_suffix = ""
    else:
        label = "flag" if overall == "flagged" else "note"
        verdict_suffix = ", ".join(f"{b} {label}" for b in suffix_bits)

    return AllocRatioRow(
        benchmark=java.benchmark,
        mode=java.mode,
        count_ratio=count_ratio,
        byte_ratio=byte_ratio,
        rss_ratio=rss_ratio,
        count_verdict=count_verdict,
        byte_verdict=byte_verdict,
        rss_verdict=rss_verdict,
        overall_verdict=overall,
        verdict_suffix=verdict_suffix,
        java=java,
        c=c,
    )


@dataclass
class SanityGateFailure:
    reason: str
    details: dict


def jfr_gc_cross_check(jfr_bytes: int, gc_bytes: int) -> Optional[SanityGateFailure]:
    """JFR total bytes and -Xlog:gc total bytes must agree within +/- 5%."""
    if gc_bytes == 0:
        return SanityGateFailure(
            reason="JFR/GC cross-check: gc_bytes is zero",
            details={"jfr_bytes": jfr_bytes, "gc_bytes": gc_bytes},
        )
    ratio = jfr_bytes / gc_bytes
    if abs(ratio - 1.0) > 0.05:
        return SanityGateFailure(
            reason=f"JFR/GC bytes agreement out of tolerance: ratio={ratio:.3f}",
            details={"jfr_bytes": jfr_bytes, "gc_bytes": gc_bytes, "ratio": ratio},
        )
    return None


def determinism_check(run_a_bytes: int, run_b_bytes: int) -> Optional[SanityGateFailure]:
    """Two runs of the same benchmark must agree on total bytes within 1%."""
    if run_a_bytes == 0 or run_b_bytes == 0:
        return SanityGateFailure(
            reason="Determinism check: one run reported zero bytes",
            details={"run_a": run_a_bytes, "run_b": run_b_bytes},
        )
    ratio = run_a_bytes / run_b_bytes
    if abs(ratio - 1.0) > 0.01:
        return SanityGateFailure(
            reason=f"Determinism check failed: runs disagree by more than 1% (ratio={ratio:.4f})",
            details={"run_a": run_a_bytes, "run_b": run_b_bytes, "ratio": ratio},
        )
    return None


# ---------------------------------------------------------------------------
# Markdown renderers
# ---------------------------------------------------------------------------

def _fmt_bytes(n: int) -> str:
    for unit, cutoff in [("GB", 1024**3), ("MB", 1024**2), ("KB", 1024)]:
        if n >= cutoff:
            return f"{n/cutoff:.2f} {unit}"
    return f"{n} B"


def _fmt_count(n: int) -> str:
    if n >= 1_000_000:
        return f"{n/1_000_000:.1f}M"
    if n >= 1_000:
        return f"{n/1_000:.1f}K"
    return str(n)


def _fmt_ratio(r: Optional[float]) -> str:
    return "—" if r is None else f"{r:.2f}×"


def render_scorecard_table(rows: list[AllocRatioRow]) -> str:
    """Emit the N-row scorecard table for docs/benchmark-fidelity-scorecard.md."""
    out = [
        "| Benchmark | Mode | C allocs | Java allocs | Count ratio | C bytes | Java bytes | Byte ratio | RSS ratio | Verdict |",
        "|-----------|:----:|---------:|------------:|:-----------:|--------:|-----------:|:---------:|:---------:|:-------:|",
    ]
    for r in rows:
        c_allocs = _fmt_count(r.c.total_alloc_count) if r.mode == "exact" else "—"
        j_allocs = (
            _fmt_count(r.java.total_alloc_count)
            if r.java.total_alloc_count is not None else "—"
        )
        verdict = r.overall_verdict
        if r.verdict_suffix:
            verdict = f"{verdict} ({r.verdict_suffix})"
        out.append(
            f"| c-{r.benchmark} | {r.mode} | {c_allocs} | {j_allocs} | "
            f"{_fmt_ratio(r.count_ratio)} | "
            f"{_fmt_bytes(r.c.total_alloc_bytes)} | "
            f"{_fmt_bytes(r.java.total_alloc_bytes)} | "
            f"{_fmt_ratio(r.byte_ratio)} | {_fmt_ratio(r.rss_ratio)} | {verdict} |"
        )
    return "\n".join(out) + "\n"


def render_fidelity_block(row: AllocRatioRow) -> str:
    """Emit the 'Allocation Pressure' section for c-<bench>/FIDELITY.md."""
    if row.mode == "aggregate":
        return (
            f"## Allocation Pressure (vs Java DaCapo, {row.java.size} size)\n\n"
            f"Captured via `-Xlog:gc*` aggregate on {row.java.host}, "
            f"{row.java.jdk_version.strip()}.\n\n"
            f"| Metric | C | Java | Ratio |\n"
            f"|---|---:|---:|:---:|\n"
            f"| Allocated bytes | {_fmt_bytes(row.c.total_alloc_bytes)} | "
            f"{_fmt_bytes(row.java.total_alloc_bytes)} | {_fmt_ratio(row.byte_ratio)} |\n"
            f"| Peak RSS / heap | {_fmt_bytes(row.c.peak_rss_bytes)} | "
            f"{_fmt_bytes(row.java.peak_heap_bytes)} | {_fmt_ratio(row.rss_ratio)} |\n\n"
            f"**Verdict: {row.overall_verdict}**"
            f"{' (' + row.verdict_suffix + ')' if row.verdict_suffix else ''}\n"
        )

    hist_rows = []
    c_total = max(1, row.c.total_alloc_count)
    j_total = max(1, row.java.total_alloc_count or 1)
    for label, c_val, j_val in [
        ("≤ 16 B", row.c.size_histogram.le_16, row.java.size_histogram.le_16),
        ("17–64 B", row.c.size_histogram.r17_64, row.java.size_histogram.r17_64),
        ("65–256 B", row.c.size_histogram.r65_256, row.java.size_histogram.r65_256),
        ("257–1024 B", row.c.size_histogram.r257_1024, row.java.size_histogram.r257_1024),
        ("> 1024 B", row.c.size_histogram.gt_1024, row.java.size_histogram.gt_1024),
    ]:
        hist_rows.append(
            f"| {label} | {100*c_val/c_total:.1f}% | {100*j_val/j_total:.1f}% |"
        )

    top_types_lines = []
    j_alloc_bytes = max(1, row.java.total_alloc_bytes)
    for t in row.java.top_types_by_bytes or []:
        pct = 100 * t["bytes"] / j_alloc_bytes
        top_types_lines.append(
            f"- `{t['class']}` — {_fmt_bytes(t['bytes'])}, "
            f"{_fmt_count(t['count'])} objects, {pct:.1f}% of total"
        )

    return (
        f"## Allocation Pressure (vs Java DaCapo, {row.java.size} size)\n\n"
        f"Captured via JFR with `-XX:-UseTLAB` on {row.java.host}, "
        f"{row.java.jdk_version.strip()}.\n"
        f"Raw data: `perf_harness/results_alloc_fidelity/{row.benchmark}_{row.java.size}.jfr` (gitignored).\n\n"
        f"| Metric | C | Java | Ratio |\n"
        f"|---|---:|---:|:---:|\n"
        f"| Allocation count | {_fmt_count(row.c.total_alloc_count)} | "
        f"{_fmt_count(row.java.total_alloc_count)} | {_fmt_ratio(row.count_ratio)} |\n"
        f"| Allocated bytes | {_fmt_bytes(row.c.total_alloc_bytes)} | "
        f"{_fmt_bytes(row.java.total_alloc_bytes)} | {_fmt_ratio(row.byte_ratio)} |\n"
        f"| Peak RSS / heap | {_fmt_bytes(row.c.peak_rss_bytes)} | "
        f"{_fmt_bytes(row.java.peak_heap_bytes)} | {_fmt_ratio(row.rss_ratio)} |\n\n"
        f"### Size distribution (% of total allocations)\n\n"
        f"| Bucket | C | Java |\n|---|---:|---:|\n"
        + "\n".join(hist_rows) + "\n\n"
        f"### Top 5 Java allocation types (by bytes)\n\n"
        + ("\n".join(top_types_lines) if top_types_lines else "_(none recorded)_") + "\n\n"
        f"**Verdict: {row.overall_verdict}**"
        f"{' (' + row.verdict_suffix + ')' if row.verdict_suffix else ''}\n"
    )
