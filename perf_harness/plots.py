"""Render per-benchmark bar charts, RSS-over-time plots, and summary tables.

Each benchmark gets its own subdirectory under plots/ with:
  - bar charts for headline metrics (wall time, RSS, cycles, page faults, …)
  - an RSS-over-time line plot
  - a plain-text summary table

A top-level overview page is also generated with cross-benchmark comparison.
"""
from __future__ import annotations

import json
from collections import defaultdict
from pathlib import Path
from typing import Any

import matplotlib

matplotlib.use("Agg")  # headless
import matplotlib.pyplot as plt
import numpy as np

from perf_harness.aggregate import aggregate, load_jsonl
from perf_harness.result_validation import is_effective_ok

import re

_C_OPT_RE = re.compile(r"^c-(O[0-3])-(glibc|mimalloc|jemalloc|asan)$")


def _decode_c_config(cfg: str) -> tuple[str | None, str | None]:
    """Return (opt_level, flavor) for a c-O<N>-<flavor> label, else (None, None)."""
    m = _C_OPT_RE.match(cfg)
    if not m:
        return (None, None)
    return (m.group(1), m.group(2))


# Metrics shown as individual bar charts per benchmark.
HEADLINE_METRICS = [
    ("wall_seconds", "Wall time (s)"),
    ("dacapo_iter_seconds", "DaCapo iter time (s)"),
    ("peak_rss_kb", "Peak RSS (KB)"),
    ("perf.cycles", "CPU cycles"),
    ("perf.page-faults", "Page faults"),
    ("perf.cache-misses", "Cache misses"),
    ("perf.LLC-load-misses", "LLC load misses"),
    ("perf.dTLB-load-misses", "dTLB load misses"),
    ("perf.l1d_cache_refill", "L1D cache refills"),
    ("perf.l1d_tlb_refill", "L1D TLB refills"),
    ("perf.l2d_cache_refill", "L2D cache refills"),
    ("perf.context-switches", "Context switches"),
]

# Extended set for the summary table.
TABLE_METRICS = [
    "wall_seconds",
    "dacapo_iter_seconds",
    "jvm_overhead_seconds",
    "peak_rss_kb",
    "perf.cycles",
    "perf.instructions",
    "perf.cache-misses",
    "perf.LLC-load-misses",
    "perf.dTLB-load-misses",
    "perf.l1d_cache_refill",
    "perf.l1d_tlb_refill",
    "perf.l2d_cache_refill",
    "perf.l1i_cache_refill",
    "perf.l1i_tlb_refill",
    "perf.branch-misses",
    "perf.br_mis_pred",
    "perf.page-faults",
    "perf.context-switches",
    "perf_task_clock_seconds",
]


def render_all_plots(results_dir: Path, sources: list[Path] | None = None) -> None:
    """Render plots into `results_dir/plots/`.

    If `sources` is given, merges raw.jsonl from each source bundle.
    Otherwise reads `results_dir/raw.jsonl` (back-compat).
    """
    plots_dir = results_dir / "plots"
    plots_dir.mkdir(exist_ok=True)

    if sources:
        # Arch-mismatch guard.
        vendors = []
        for s in sources:
            info_path = Path(s) / "run_info.txt"
            if info_path.exists():
                try:
                    vendors.append(json.loads(info_path.read_text()).get("cpu_model", "unknown"))
                except (ValueError, OSError):
                    vendors.append("unknown")

        def _arch(v: str) -> str:
            v = v.lower()
            if "aarch64" in v or "arm" in v or "graviton" in v:
                return "arm64"
            if "x86" in v or "amd" in v or "intel" in v:
                return "x86_64"
            return "unknown"
        archs = {_arch(v) for v in vendors if v != "unknown"}
        if len(archs) > 1:
            raise ValueError(f"CPU architecture mismatch across bundles: {vendors}")

        rows = []
        for s in sources:
            rows.extend(load_jsonl(Path(s) / "raw.jsonl"))
    else:
        rows = load_jsonl(results_dir / "raw.jsonl")

    summary = aggregate(rows)

    benchmarks = sorted({r["benchmark"] for r in summary})

    for bench in benchmarks:
        bench_dir = plots_dir / bench
        bench_dir.mkdir(exist_ok=True)

        bench_summary = [r for r in summary if r["benchmark"] == bench]
        bench_rows = [r for r in rows if r["benchmark"] == bench]

        _render_benchmark_bars(bench, bench_summary, bench_dir)
        _render_benchmark_rss(bench, bench_rows, bench_dir)
        _render_summary_table(bench, bench_summary, bench_dir)

    # Cross-benchmark overview charts
    _render_overview_bars(summary, plots_dir)
    _render_overview_rss(rows, plots_dir)

    # New: opt-level + allocator + ASan plots
    for bench in benchmarks:
        bench_dir = plots_dir / bench
        bench_dir.mkdir(exist_ok=True)
        _render_exec_time_by_opt(bench, summary, bench_dir)
        _render_exec_time_at_opt(bench, summary, bench_dir)
        _render_exec_time_by_allocator(bench, summary, bench_dir)
        _render_heap_sweep_dacapo_normalized(bench, summary, bench_dir)
        _render_heap_sweep_dacapo_normalized(bench, summary, bench_dir, baseline_kind="cpp")
        _render_heap_sweep_iter(bench, summary, bench_dir)
        _render_heap_sweep_iter(bench, summary, bench_dir, baseline_kind="cpp")
        bench_rows = [r for r in rows if r["benchmark"] == bench]
        _render_benchmark_rss_per_opt(bench, bench_rows, bench_dir)
    _render_allocator_deepdive(summary, plots_dir)
    _render_asan_overhead(summary, plots_dir)

    # Heap-size sweep plots (if heap-size configs present)
    for bench in benchmarks:
        bench_summary = [r for r in summary if r["benchmark"] == bench]
        _render_heap_sweep(bench, bench_summary, plots_dir / bench)
        _render_heap_sweep(bench, bench_summary, plots_dir / bench, baseline_kind="cpp")
        _render_heap_sweep_normalized(bench, bench_summary, plots_dir / bench)
        _render_heap_sweep_normalized(bench, bench_summary, plots_dir / bench, baseline_kind="cpp")


# ---------------------------------------------------------------------------
# Per-benchmark plots
# ---------------------------------------------------------------------------

def _render_benchmark_bars(bench: str, summary: list[dict], out_dir: Path) -> None:
    """One bar chart per headline metric, comparing configs for a single benchmark."""
    for metric_key, metric_label in HEADLINE_METRICS:
        data = [r for r in summary if r["metric"] == metric_key and r["median"] is not None]
        if not data:
            continue

        configs = sorted({r["config"] for r in data}, key=_config_sort_key)
        medians = [_get(data, c, "median") for c in configs]
        mads = [_get(data, c, "mad") for c in configs]
        colors = [_config_color(c) for c in configs]

        fig, ax = plt.subplots(figsize=(max(5, len(configs) * 0.9), 4))
        x = np.arange(len(configs))
        ax.bar(x, medians, yerr=mads, color=colors, capsize=4, width=0.6, edgecolor="black", linewidth=0.4)
        ax.set_xticks(x)
        ax.set_xticklabels(configs, rotation=35, ha="right", fontsize=9)
        ax.set_ylabel(metric_label, fontsize=10)
        ax.set_title(f"{bench} — {metric_label}", fontsize=12, fontweight="bold")
        ax.yaxis.grid(True, alpha=0.3)
        fig.tight_layout()
        safe_name = metric_key.replace(".", "_")
        fig.savefig(out_dir / f"{safe_name}.png", dpi=140)
        plt.close(fig)


def _render_benchmark_rss(bench: str, rows: list[dict], out_dir: Path) -> None:
    """RSS-over-time line plot for one benchmark."""
    ok_rows = [r for r in rows if is_effective_ok(r) and not r.get("dropped") and r.get("rss_curve")]
    if not ok_rows:
        return

    fig, ax = plt.subplots(figsize=(9, 4.5))
    seen: set[str] = set()
    plotted = False
    for row in sorted(ok_rows, key=lambda r: _config_sort_key(r["config"])):
        cfg = row["config"]
        if cfg in seen:
            continue
        seen.add(cfg)
        curve = row["rss_curve"]
        if len(curve) < 2:
            continue
        t0 = curve[0][0]
        t = [(p[0] - t0) / 1e9 for p in curve]
        rss_mb = [p[1] / 1024 for p in curve]
        ax.plot(t, rss_mb, label=cfg, linewidth=1.4, color=_config_color(cfg))
        plotted = True

    ax.set_xlabel("seconds", fontsize=10)
    ax.set_ylabel("RSS (MB)", fontsize=10)
    ax.set_title(f"{bench} — RSS over time", fontsize=12, fontweight="bold")
    if plotted:
        ax.legend(loc="best", fontsize=8, ncol=2)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(out_dir / "rss_over_time.png", dpi=140)
    plt.close(fig)


def _render_benchmark_rss_per_opt(bench: str, rows: list[dict], out_dir: Path) -> None:
    """RSS-over-time, split by opt level — one chart per opt.

    Produces rss_over_time_O0.png ... rss_over_time_O3.png. Each chart only
    shows configs at that opt level (glibc/mimalloc/jemalloc/asan), so the
    spaghetti from the combined chart is broken up into 4 readable views.
    """
    for opt in ("O0", "O1", "O2", "O3"):
        ok_rows = [r for r in rows
                   if is_effective_ok(r) and not r.get("dropped")
                   and r.get("rss_curve")
                   and _decode_c_config(r["config"])[0] == opt]
        if not ok_rows:
            continue

        fig, ax = plt.subplots(figsize=(8, 4))
        flavor_color = {
            "glibc": "#1f77b4", "mimalloc": "#2ca02c",
            "jemalloc": "#ff7f0e", "asan": "#7f7f7f",
        }
        seen: set[str] = set()
        plotted = False
        for row in ok_rows:
            cfg = row["config"]
            if cfg in seen:
                continue
            seen.add(cfg)
            curve = row["rss_curve"]
            if len(curve) < 2:
                continue
            t0 = curve[0][0]
            t = [(p[0] - t0) / 1e9 for p in curve]
            rss_mb = [p[1] / 1024 for p in curve]
            _, flav = _decode_c_config(cfg)
            ax.plot(t, rss_mb, label=flav, linewidth=1.5,
                    color=flavor_color.get(flav, "#7f7f7f"))
            plotted = True

        ax.set_xlabel("seconds")
        ax.set_ylabel("RSS (MB)")
        ax.set_title(f"{bench} @ -{opt} — RSS over time",
                     fontsize=11, fontweight="bold")
        if plotted:
            ax.legend(loc="best", fontsize=9)
        ax.yaxis.grid(True, alpha=0.3)
        fig.tight_layout()
        fig.savefig(out_dir / f"rss_over_time_{opt}.png", dpi=140)
        plt.close(fig)


def _render_summary_table(bench: str, summary: list[dict], out_dir: Path) -> None:
    """Write a plain-text table of all metrics for one benchmark."""
    configs = sorted({r["config"] for r in summary}, key=_config_sort_key)
    if not configs:
        return

    lines: list[str] = []
    lines.append(f"{'':>30s}  " + "  ".join(f"{c:>16s}" for c in configs))
    lines.append("-" * len(lines[0]))

    for metric in TABLE_METRICS:
        cells = []
        for cfg in configs:
            row = next((r for r in summary if r["config"] == cfg and r["metric"] == metric), None)
            if row and row["median"] is not None:
                med = row["median"]
                mad = row["mad"] if row["mad"] is not None else 0.0
                cells.append(_fmt_value(med, mad))
            else:
                cells.append(f"{'—':>16s}")
        label = metric.replace("perf.", "").replace("_", " ")
        lines.append(f"{label:>30s}  " + "  ".join(cells))

    (out_dir / "summary.txt").write_text("\n".join(lines) + "\n")


# ---------------------------------------------------------------------------
# Cross-benchmark overview
# ---------------------------------------------------------------------------

_OVERVIEW_METRICS = [
    ("wall_seconds", "Wall time (s)"),
    ("dacapo_iter_seconds", "DaCapo iter time (s)"),
    ("peak_rss_kb", "Peak RSS (KB)"),
    ("perf.cycles", "CPU cycles"),
    ("perf.page-faults", "Page faults"),
    ("perf.cache-misses", "Cache misses"),
    ("perf.LLC-load-misses", "LLC load misses"),
    ("perf.dTLB-load-misses", "dTLB load misses"),
    ("perf.l1d_cache_refill", "L1D cache refills"),
    ("perf.l1d_tlb_refill", "L1D TLB refills"),
    ("perf.l2d_cache_refill", "L2D cache refills"),
]


def _render_overview_bars(summary: list[dict], plots_dir: Path) -> None:
    """One cross-benchmark bar chart per overview metric."""
    for metric_key, metric_label in _OVERVIEW_METRICS:
        data = [r for r in summary if r["metric"] == metric_key and r["median"] is not None]
        if not data:
            continue
        benchmarks = sorted({r["benchmark"] for r in data})
        configs = sorted({r["config"] for r in data}, key=_config_sort_key)

        x = np.arange(len(benchmarks))
        width = 0.8 / max(len(configs), 1)

        fig, ax = plt.subplots(figsize=(max(8, len(benchmarks) * 1.5), 5))
        for i, config in enumerate(configs):
            medians = []
            mads = []
            for b in benchmarks:
                cells = [r for r in data if r["benchmark"] == b and r["config"] == config]
                medians.append(cells[0]["median"] if cells else 0.0)
                mads.append(cells[0]["mad"] if cells and cells[0]["mad"] is not None else 0.0)
            ax.bar(
                x + i * width, medians, width, yerr=mads,
                label=config, capsize=3, color=_config_color(config),
                edgecolor="black", linewidth=0.3,
            )

        ax.set_xticks(x + width * (len(configs) - 1) / 2)
        ax.set_xticklabels(benchmarks, rotation=30, ha="right")
        ax.set_ylabel(metric_label)
        ax.set_title(f"{metric_label} — all benchmarks (median ± MAD)")
        ax.legend(loc="upper left", fontsize="small", ncol=2)
        ax.yaxis.grid(True, alpha=0.3)
        fig.tight_layout()
        safe_name = metric_key.replace(".", "_")
        fig.savefig(plots_dir / f"overview_{safe_name}.png", dpi=120)
        plt.close(fig)


def _render_overview_rss(rows: list[dict], plots_dir: Path) -> None:
    """One combined RSS-over-time plot per benchmark (top-level overview)."""
    by_bench: dict[str, list[dict]] = defaultdict(list)
    for row in rows:
        if row.get("dropped") or not is_effective_ok(row):
            continue
        if not row.get("rss_curve"):
            continue
        by_bench[row["benchmark"]].append(row)

    for bench, entries in by_bench.items():
        fig, ax = plt.subplots(figsize=(10, 5))
        seen: set[str] = set()
        plotted = False
        for row in sorted(entries, key=lambda r: _config_sort_key(r["config"])):
            cfg = row["config"]
            if cfg in seen:
                continue
            seen.add(cfg)
            curve = row["rss_curve"]
            if len(curve) < 2:
                continue
            t = [(p[0] - curve[0][0]) / 1e9 for p in curve]
            rss_mb = [p[1] / 1024 for p in curve]
            ax.plot(t, rss_mb, label=cfg, linewidth=1.2, color=_config_color(cfg))
            plotted = True
        ax.set_xlabel("seconds")
        ax.set_ylabel("RSS (MB)")
        ax.set_title(f"{bench} — RSS over time")
        if plotted:
            ax.legend(loc="best", fontsize="small", ncol=2)
        ax.yaxis.grid(True, alpha=0.3)
        fig.tight_layout()
        fig.savefig(plots_dir / f"overview_rss_{bench}.png", dpi=120)
        plt.close(fig)


# ---------------------------------------------------------------------------
# Heap-size sweep
# ---------------------------------------------------------------------------

_HEAP_RE_PATTERN = r"^java-(\w+)-Xmx(.+)$"


def _baseline_filter(cfg: str, kind: str) -> bool:
    """Return True if `cfg` is a baseline of the requested kind.

    kind="all": both C and C++ baselines (existing behavior).
    kind="c":   only c-* baselines.
    kind="cpp": only cpp-* baselines.
    """
    if kind == "cpp":
        return cfg.startswith("cpp-")
    if kind == "c":
        return cfg.startswith("c-") and not cfg.startswith("cpp-")
    return cfg.startswith("c-") or cfg.startswith("cpp-")


def _suffix_for(kind: str) -> str:
    return {"cpp": "_vs_cpp", "c": "_vs_c"}.get(kind, "")


def _render_heap_sweep(bench: str, summary: list[dict], out_dir: Path,
                      baseline_kind: str = "all") -> None:
    """Wall time vs heap size — reproduces the Hertz & Berger key graph.

    X-axis: heap size.  Each GC gets its own line.  C allocator medians are
    drawn as horizontal reference lines.

    `baseline_kind` selects which horizontal references to draw:
      "all" — both C and C++ ports (default; produces heap_sweep.png).
      "cpp" — only C++ ports (produces heap_sweep_vs_cpp.png).
    """
    import re

    # Collect heap-sweep configs: {gc: [(heap_size_str, median_wall)]}
    gc_data: dict[str, list[tuple[str, float, float]]] = defaultdict(list)
    for r in summary:
        if r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        m = re.match(_HEAP_RE_PATTERN, r["config"])
        if m:
            gc_name, heap_str = m.group(1), m.group(2)
            gc_data[gc_name].append((heap_str, r["median"], r["mad"] or 0.0))

    if not gc_data:
        return  # no heap-sweep data for this benchmark

    # Collect baselines per the requested kind.
    c_baselines: list[tuple[str, float]] = []
    for r in summary:
        if r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        cfg = r["config"]
        if _baseline_filter(cfg, baseline_kind):
            c_baselines.append((cfg, r["median"]))

    if baseline_kind == "cpp" and not c_baselines:
        return  # no cpp data for this benchmark — skip the vs_cpp variant

    fig, ax = plt.subplots(figsize=(9, 5))
    heap_ticks = _heap_tick_pairs(gc_data)

    for gc_name, points in sorted(gc_data.items()):
        points.sort(key=lambda p: _parse_heap_bytes(p[0]))
        x_values = [_parse_heap_bytes(p[0]) / (1024**2) for p in points]
        medians = [p[1] for p in points]
        mads = [p[2] for p in points]
        color = _config_color(f"java-{gc_name}")
        ax.errorbar(x_values, medians, yerr=mads, marker="o", capsize=4,
                     label=f"java-{gc_name}", color=color, linewidth=1.5)

    for cfg, med in c_baselines:
        ax.axhline(y=med, linestyle="--", linewidth=1, color=_config_color(cfg),
                    label=cfg, alpha=0.7)

    ax.set_xticks([b / (1024**2) for b, _ in heap_ticks])
    ax.set_xticklabels([label for _, label in heap_ticks], rotation=30, ha="right", fontsize=9)
    ax.set_xlabel("Heap size (-Xmx)", fontsize=10)
    ax.set_ylabel("Wall time (s)", fontsize=10)
    ref_kind = "C++" if baseline_kind == "cpp" else "C"
    title = f"{bench} — Wall time vs heap size (vs {ref_kind} baselines)"
    if baseline_kind == "cpp" and bench == "biojava":
        title = f"{bench} — Normalized GC overhead (Hertz & Berger style)"
    ax.set_title(title, fontsize=12, fontweight="bold")
    ax.legend(loc="best", fontsize=8, ncol=2)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    out_dir.mkdir(exist_ok=True)
    fig.savefig(out_dir / f"heap_sweep{_suffix_for(baseline_kind)}.png", dpi=140)
    plt.close(fig)


def _parse_heap_bytes(s: str) -> int:
    """Parse '64m' / '1g' / '512k' into bytes for sorting."""
    s = s.lower().strip()
    multiplier = {"k": 1024, "m": 1024**2, "g": 1024**3}
    if s[-1] in multiplier:
        return int(s[:-1]) * multiplier[s[-1]]
    return int(s)


def _heap_tick_pairs(gc_data: dict[str, list[tuple[str, float, float]]]) -> list[tuple[int, str]]:
    """Return unique heap sizes sorted numerically for x-axis ticks."""
    labels_by_bytes: dict[int, str] = {}
    for points in gc_data.values():
        for heap_str, _, _ in points:
            heap_bytes = _parse_heap_bytes(heap_str)
            labels_by_bytes.setdefault(heap_bytes, heap_str)
    return sorted(labels_by_bytes.items())


def _render_heap_sweep_normalized(bench: str, summary: list[dict], out_dir: Path,
                                  baseline_kind: str = "all") -> None:
    """Hertz & Berger normalized chart: GC overhead vs heap multiplier.

    Y-axis: wall time normalized to c-glibc baseline (== 1.0).
    X-axis: heap-size multiplier of the smallest heap that ran.

    The c-glibc baseline draws as the horizontal y=1 line; cpp-* lines
    appear as additional horizontal references showing how the cpp port
    compares to the C-SimplifiedInvIndex baseline.
    """
    import re

    # Collect heap-sweep configs: {gc: [(heap_bytes, median_wall, mad)]}
    gc_data: dict[str, list[tuple[int, float, float]]] = defaultdict(list)
    for r in summary:
        if r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        m = re.match(_HEAP_RE_PATTERN, r["config"])
        if m:
            gc_name, heap_str = m.group(1), m.group(2)
            gc_data[gc_name].append(
                (_parse_heap_bytes(heap_str), r["median"], r["mad"] or 0.0))

    if not gc_data:
        return

    # c-glibc baseline (denominator).
    c_glibc = next(
        (r["median"] for r in summary
         if r["metric"] == "wall_seconds" and r["config"] == "c-glibc"
         and r["median"] is not None),
        None)
    if c_glibc is None or c_glibc <= 0:
        return  # no baseline, can't normalize

    # Other C / cpp horizontal lines (also normalized).
    other_baselines: list[tuple[str, float]] = []
    for r in summary:
        if r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        cfg = r["config"]
        if cfg == "c-glibc":
            continue
        if _baseline_filter(cfg, baseline_kind):
            if baseline_kind == "cpp" and bench == "biojava" and not cfg.startswith("cpp-a3-"):
                continue
            other_baselines.append((cfg, r["median"] / c_glibc))

    if baseline_kind == "cpp" and not other_baselines:
        return

    fig, ax = plt.subplots(figsize=(9, 5))

    # baseline line at y=1.
    ax.axhline(y=1.0, linestyle="--", linewidth=1.2,
               color=_config_color("c-glibc"), label="c-glibc (baseline)",
               alpha=0.85)
    for cfg, ratio in sorted(other_baselines):
        ax.axhline(y=ratio, linestyle=":", linewidth=1.2,
                   color=_config_color(cfg), label=cfg, alpha=0.85)

    # Per-GC normalization: each GC anchors to ITS OWN smallest heap as 1×.
    # This collapses all curves onto a 1×–6× span regardless of how big
    # each GC's minimum heap is — matches the published H&B figures.
    for gc_name, points in sorted(gc_data.items()):
        points.sort(key=lambda p: p[0])
        per_gc_min = points[0][0]
        multipliers = [p[0] / per_gc_min for p in points]
        normalized = [p[1] / c_glibc for p in points]
        norm_mads = [p[2] / c_glibc for p in points]
        color = _config_color(f"java-{gc_name}")
        ax.errorbar(multipliers, normalized, yerr=norm_mads, marker="o",
                    capsize=4, label=f"java-{gc_name}", color=color,
                    linewidth=1.5)

    # x-axis: snap to canonical heap_sweep_multipliers from benchmarks.yaml.
    canonical = [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    ax.set_xticks(canonical)
    ax.set_xticklabels([f"{m:g}×" for m in canonical], fontsize=9)
    ax.set_xlim(0.85, 6.4)
    ax.set_xlabel("Heap size / GMD  (H&B x-axis)", fontsize=10)
    ax.set_ylabel("Wall time / c-glibc  (H&B y-axis)", fontsize=10)
    ax.set_title(f"{bench} — Normalized GC overhead (Hertz & Berger style)",
                 fontsize=12, fontweight="bold")
    ax.legend(loc="best", fontsize=8, ncol=2)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    out_dir.mkdir(exist_ok=True)
    fig.savefig(out_dir / f"heap_sweep_normalized{_suffix_for(baseline_kind)}.png", dpi=140)
    plt.close(fig)


# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------

# Consistent color scheme across all plots.
_CONFIG_COLORS: dict[str, str] = {
    "c-glibc": "#1f77b4",      # blue
    "c-mimalloc": "#2ca02c",    # green
    "c-jemalloc": "#ff7f0e",    # orange
    "cpp-glibc": "#0b3d6d",     # dark blue   (cpp Lucene-9.7 port)
    "cpp-mimalloc": "#1a5e1a",  # dark green
    "cpp-jemalloc": "#a04500",  # dark orange
    "java-g1": "#d62728",       # red
    "java-parallel": "#9467bd", # purple
    "java-serial": "#8c564b",   # brown
    "java-zgc": "#e377c2",      # pink
    "java-oracle-gc": "#17becf", # cyan
}


def _config_color(cfg: str) -> str:
    if cfg in _CONFIG_COLORS:
        return _CONFIG_COLORS[cfg]
    # heap-size variants like "java-g1-Xmx64m" → fall back to "java-g1"
    base = cfg.split("-Xmx")[0] if "-Xmx" in cfg else cfg
    return _CONFIG_COLORS.get(base, "#7f7f7f")


def _config_sort_key(cfg: str) -> tuple[Any, ...]:
    """Sort C configs first, then C++ ports, then Java heap variants by size."""
    if cfg.startswith("c-"):
        return (0, cfg)
    if cfg.startswith("cpp-"):
        return (1, cfg)
    m = re.match(_HEAP_RE_PATTERN, cfg)
    if m:
        gc_name, heap_str = m.group(1), m.group(2)
        return (2, f"java-{gc_name}", 1, _parse_heap_bytes(heap_str), cfg)
    if cfg.startswith("java-"):
        return (2, cfg, 0, 0, cfg)
    return (2, cfg)


def _get(data: list[dict], config: str, field: str) -> float:
    for r in data:
        if r["config"] == config:
            v = r.get(field)
            return v if v is not None else 0.0
    return 0.0


def _fmt_value(median: float, mad: float) -> str:
    """Format a metric value ± MAD for the summary table."""
    if abs(median) >= 1e6:
        return f"{median:>11.2e}±{mad:.0e}"
    if abs(median) >= 100:
        return f"{median:>11.1f}±{mad:.1f}"
    if abs(median) >= 1:
        return f"{median:>11.4f}±{mad:.4f}"
    return f"{median:>11.6f}±{mad:.6f}"


def _render_exec_time_by_opt(bench: str, summary: list[dict], out_dir: Path) -> None:
    """Bars across O0..O3, grouped by flavor, for one benchmark."""
    opts = ["O0", "O1", "O2", "O3"]
    flavors = ["glibc", "mimalloc", "jemalloc", "asan"]
    flavor_color = {
        "glibc": "#1f77b4", "mimalloc": "#2ca02c",
        "jemalloc": "#ff7f0e", "asan": "#7f7f7f",
    }

    grid: dict[tuple[str, str], tuple[float, float]] = {}
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        opt, flav = _decode_c_config(r["config"])
        if opt and flav:
            grid[(opt, flav)] = (r["median"], r.get("mad") or 0.0)
    if not grid:
        return

    fig, ax = plt.subplots(figsize=(8, 4))
    width = 0.2
    x = np.arange(len(opts))
    for i, flav in enumerate(flavors):
        meds = [grid.get((o, flav), (0.0, 0.0))[0] for o in opts]
        mads = [grid.get((o, flav), (0.0, 0.0))[1] for o in opts]
        ax.bar(x + i * width, meds, width, yerr=mads, capsize=3,
               label=flav, color=flavor_color[flav], edgecolor="black", linewidth=0.3)
    ax.set_xticks(x + 1.5 * width)
    ax.set_xticklabels(opts)
    ax.set_xlabel("Optimization level")
    ax.set_ylabel("Wall time (s)")
    ax.set_title(f"{bench} — wall time by opt × flavor (median ± MAD)")
    ax.legend(loc="best", fontsize=9)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(out_dir / "exec_time_by_opt.png", dpi=140)
    plt.close(fig)


def _render_exec_time_at_opt(bench: str, summary: list[dict], out_dir: Path) -> None:
    """One chart per opt level showing flavor comparison only.

    Produces exec_time_at_O0.png ... exec_time_at_O3.png.
    Each shows 4 bars (glibc, mimalloc, jemalloc, asan) at that single opt.
    """
    flavors = ["glibc", "mimalloc", "jemalloc", "asan"]
    flavor_color = {
        "glibc": "#1f77b4", "mimalloc": "#2ca02c",
        "jemalloc": "#ff7f0e", "asan": "#7f7f7f",
    }

    by_opt: dict[str, dict[str, tuple[float, float]]] = {}
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        opt, flav = _decode_c_config(r["config"])
        if opt and flav:
            by_opt.setdefault(opt, {})[flav] = (r["median"], r.get("mad") or 0.0)

    for opt in ("O0", "O1", "O2", "O3"):
        data = by_opt.get(opt, {})
        if not data:
            continue
        fig, ax = plt.subplots(figsize=(5, 3.5))
        meds = [data.get(f, (0.0, 0.0))[0] for f in flavors]
        mads = [data.get(f, (0.0, 0.0))[1] for f in flavors]
        colors = [flavor_color[f] for f in flavors]
        x = np.arange(len(flavors))
        ax.bar(x, meds, yerr=mads, color=colors, capsize=4, width=0.6,
               edgecolor="black", linewidth=0.4)
        ax.set_xticks(x)
        ax.set_xticklabels(flavors)
        ax.set_ylabel("Wall time (s)")
        ax.set_title(f"{bench} @ -{opt} — flavor comparison (median ± MAD)",
                     fontsize=11, fontweight="bold")
        ax.yaxis.grid(True, alpha=0.3)
        fig.tight_layout()
        fig.savefig(out_dir / f"exec_time_at_{opt}.png", dpi=140)
        plt.close(fig)


def _render_exec_time_by_allocator(bench: str, summary: list[dict], out_dir: Path) -> None:
    """One chart per allocator showing opt-level progression.

    Produces exec_time_glibc_by_opt.png, _mimalloc_by_opt.png,
    _jemalloc_by_opt.png. Each is a clean opt ladder for ONE allocator.
    """
    opts = ["O0", "O1", "O2", "O3"]
    flavor_color = {
        "glibc": "#1f77b4", "mimalloc": "#2ca02c", "jemalloc": "#ff7f0e",
    }

    by_flav: dict[str, dict[str, tuple[float, float]]] = {}
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        opt, flav = _decode_c_config(r["config"])
        if opt and flav and flav != "asan":
            by_flav.setdefault(flav, {})[opt] = (r["median"], r.get("mad") or 0.0)

    for flav in ("glibc", "mimalloc", "jemalloc"):
        data = by_flav.get(flav, {})
        if not data:
            continue
        fig, ax = plt.subplots(figsize=(5, 3.5))
        meds = [data.get(o, (0.0, 0.0))[0] for o in opts]
        mads = [data.get(o, (0.0, 0.0))[1] for o in opts]
        x = np.arange(len(opts))
        ax.errorbar(x, meds, yerr=mads, marker="o", capsize=4,
                    color=flavor_color[flav], linewidth=1.6, markersize=7)
        ax.set_xticks(x)
        ax.set_xticklabels([f"-{o}" for o in opts])
        ax.set_xlabel("Optimization level")
        ax.set_ylabel("Wall time (s)")
        ax.set_title(f"{bench} ({flav}) — opt-level progression",
                     fontsize=11, fontweight="bold")
        ax.yaxis.grid(True, alpha=0.3)
        fig.tight_layout()
        fig.savefig(out_dir / f"exec_time_{flav}_by_opt.png", dpi=140)
        plt.close(fig)


def _render_allocator_deepdive(summary: list[dict], plots_dir: Path) -> None:
    """7-row × 2-col composite at -O2 and -O3, plus delta panel."""
    benchmarks = sorted({r["benchmark"] for r in summary})
    rows: list[tuple[str, dict]] = []
    for bench in benchmarks:
        per_opt = {}
        for opt in ("O2", "O3"):
            per_alloc = {}
            for alloc in ("glibc", "mimalloc", "jemalloc"):
                cfg = f"c-{opt}-{alloc}"
                cell = next((r for r in summary
                             if r["benchmark"] == bench and r["config"] == cfg
                             and r["metric"] == "wall_seconds"), None)
                if cell and cell["median"] is not None:
                    per_alloc[alloc] = (cell["median"], cell.get("mad") or 0.0)
            per_opt[opt] = per_alloc
        if any(per_opt.values()):
            rows.append((bench, per_opt))
    if not rows:
        return

    fig, axs = plt.subplots(len(rows), 3, figsize=(12, 2.4 * len(rows)),
                            squeeze=False)
    for r, (bench, per_opt) in enumerate(rows):
        for c, opt in enumerate(("O2", "O3")):
            ax = axs[r][c]
            data = per_opt.get(opt, {})
            allocs = ["glibc", "mimalloc", "jemalloc"]
            meds = [data.get(a, (0.0, 0.0))[0] for a in allocs]
            mads = [data.get(a, (0.0, 0.0))[1] for a in allocs]
            ax.bar(allocs, meds, yerr=mads, capsize=3,
                   color=["#1f77b4", "#2ca02c", "#ff7f0e"],
                   edgecolor="black", linewidth=0.3)
            ax.set_title(f"{bench} @ -{opt}", fontsize=9)
            ax.set_ylabel("wall (s)" if c == 0 else "")
            ax.tick_params(labelsize=8)

        # Delta panel: percent vs glibc, averaged over O2/O3.
        ax = axs[r][2]
        deltas = {a: [] for a in ("mimalloc", "jemalloc")}
        for opt in ("O2", "O3"):
            data = per_opt.get(opt, {})
            base = data.get("glibc", (None, 0.0))[0]
            if not base:
                continue
            for a in deltas:
                v = data.get(a, (None, 0.0))[0]
                if v is not None:
                    deltas[a].append((v - base) / base * 100.0)
        for a in deltas:
            deltas[a] = sum(deltas[a]) / len(deltas[a]) if deltas[a] else 0.0
        names = list(deltas)
        vals = [deltas[a] for a in names]
        colors = ["#2ca02c", "#ff7f0e"]
        ax.bar(names, vals, color=colors, edgecolor="black", linewidth=0.3)
        ax.axhline(0, linewidth=0.6, color="black")
        ax.set_title("Δ% vs glibc", fontsize=9)
        ax.set_ylabel("%" if r == 0 else "")
        ax.tick_params(labelsize=8)

    fig.suptitle("Allocator deep-dive (median wall time, MAD bars)", fontsize=11)
    fig.tight_layout(rect=[0, 0, 1, 0.97])
    fig.savefig(plots_dir / "allocator_deepdive.png", dpi=140)
    plt.close(fig)


def _render_asan_overhead(summary: list[dict], plots_dir: Path) -> None:
    """For each (bench, opt), overlay ASan-perf as a translucent bar over glibc."""
    benchmarks = sorted({r["benchmark"] for r in summary})
    opts = ["O0", "O1", "O2", "O3"]

    rows: list[tuple[str, dict]] = []
    for bench in benchmarks:
        per_opt: dict[str, tuple[float, float]] = {}
        for opt in opts:
            base = next((r for r in summary
                         if r["benchmark"] == bench and r["config"] == f"c-{opt}-glibc"
                         and r["metric"] == "wall_seconds" and r["median"] is not None), None)
            asan = next((r for r in summary
                         if r["benchmark"] == bench and r["config"] == f"c-{opt}-asan"
                         and r["metric"] == "wall_seconds" and r["median"] is not None), None)
            if base and asan:
                per_opt[opt] = (base["median"], asan["median"])
        if per_opt:
            rows.append((bench, per_opt))
    if not rows:
        return

    fig, ax = plt.subplots(figsize=(max(8, len(rows) * 1.5), 5))
    bench_x = np.arange(len(rows))
    width = 0.2
    for i, opt in enumerate(opts):
        bases = [r[1].get(opt, (0.0, 0.0))[0] for r in rows]
        asans = [r[1].get(opt, (0.0, 0.0))[1] for r in rows]
        ax.bar(bench_x + i * width, bases, width, label=f"glibc {opt}",
               color="#1f77b4", alpha=0.6, edgecolor="black", linewidth=0.3)
        ax.bar(bench_x + i * width, asans, width, label=f"asan {opt}",
               color="#7f7f7f", alpha=0.4, edgecolor="black", linewidth=0.3)
    ax.set_xticks(bench_x + 1.5 * width)
    ax.set_xticklabels([r[0] for r in rows], rotation=30, ha="right")
    ax.set_ylabel("Wall time (s)")
    ax.set_title("ASan overhead — translucent overlay over glibc baseline")
    ax.legend(loc="upper left", fontsize=8, ncol=4)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(plots_dir / "asan_overhead.png", dpi=140)
    plt.close(fig)


def _render_heap_sweep_dacapo_normalized(
    bench: str, summary: list[dict], out_dir: Path,
    baseline_kind: str = "all",
) -> None:
    """Hertz & Berger normalized chart, but with DaCapo iteration time on Y.

    Y = median(dacapo_iter_seconds) / median(c-glibc wall_seconds)
    Mirrors the existing _render_heap_sweep_normalized but uses the harness's
    `dacapo_iter_seconds` metric so JVM startup/JIT noise are excluded.
    """
    heap_re = re.compile(r"^java-(\w+)-Xmx(.+)$")

    # C-glibc wall_seconds median is the denominator (== 1.0 reference).
    c_glibc = next((r for r in summary
                    if r["benchmark"] == bench and r["config"] == "c-glibc"
                    and r["metric"] == "wall_seconds" and r["median"] is not None),
                   None)
    # Fall back to c-O2-glibc when the new naming scheme is in use.
    if c_glibc is None:
        c_glibc = next((r for r in summary
                        if r["benchmark"] == bench and r["config"] == "c-O2-glibc"
                        and r["metric"] == "wall_seconds" and r["median"] is not None),
                       None)
    if c_glibc is None or c_glibc["median"] in (None, 0):
        return
    denom = c_glibc["median"]

    gc_data: dict[str, list[tuple[str, float, float]]] = defaultdict(list)
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "dacapo_iter_seconds" or r["median"] is None:
            continue
        m = heap_re.match(r["config"])
        if m:
            gc_data[m.group(1)].append((m.group(2), r["median"], r.get("mad") or 0.0))
    if not gc_data:
        return

    fig, ax = plt.subplots(figsize=(9, 5))

    # baseline at y=1
    ax.axhline(y=1.0, linestyle="--", linewidth=1.2,
               color=_config_color("c-glibc"), label="c-glibc (baseline)",
               alpha=0.85)

    # Other C / cpp horizontal references (normalized to denom).
    seen: set[str] = set()
    have_extra = False
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        cfg = r["config"]
        if cfg in seen or cfg in ("c-glibc", "c-O2-glibc"):
            continue
        if not _baseline_filter(cfg, baseline_kind):
            continue
        if baseline_kind == "cpp" and bench == "biojava" and not cfg.startswith("cpp-a3-"):
            continue
        seen.add(cfg)
        have_extra = True
        ax.axhline(y=r["median"] / denom, linestyle=":", linewidth=1.2,
                   color=_config_color(cfg), label=cfg, alpha=0.85)
    if baseline_kind == "cpp" and not have_extra:
        plt.close(fig)
        return

    # Per-GC normalization: each GC anchors to ITS OWN smallest heap as 1×.
    for gc_name, points in sorted(gc_data.items()):
        points.sort(key=lambda p: _parse_heap_bytes(p[0]))
        per_gc_min = _parse_heap_bytes(points[0][0])
        multipliers = [_parse_heap_bytes(p[0]) / per_gc_min for p in points]
        norm = [p[1] / denom for p in points]
        norm_mads = [p[2] / denom for p in points]
        ax.errorbar(multipliers, norm, yerr=norm_mads, marker="o", capsize=4,
                    label=f"java-{gc_name}", color=_config_color(f"java-{gc_name}"),
                    linewidth=1.5)

    canonical = [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
    ax.set_xticks(canonical)
    ax.set_xticklabels([f"{m:g}×" for m in canonical], fontsize=9)
    ax.set_xlim(0.85, 6.4)
    ax.set_xlabel("Heap size / GMD  (H&B x-axis)", fontsize=10)
    ax.set_ylabel("DaCapo iteration time (s) / c-glibc  (H&B y-axis)", fontsize=10)
    ax.set_title(f"{bench} — Normalized GC overhead (Hertz & Berger style)",
                 fontsize=12, fontweight="bold")
    ax.legend(loc="best", fontsize=8, ncol=2)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    out_dir.mkdir(exist_ok=True)
    fig.savefig(out_dir / f"heap_sweep_dacapo_normalized{_suffix_for(baseline_kind)}.png", dpi=140)
    plt.close(fig)


def _render_heap_sweep_iter(bench: str, summary: list[dict], out_dir: Path,
                            baseline_kind: str = "all") -> None:
    """Raw heap-sweep on Java's measured iteration only.

    Same shape as `_render_heap_sweep`, but the Java Y-values come from
    `dacapo_iter_seconds` (the post-warmup measured iteration that DaCapo
    self-reports as 'PASSED in N msec') instead of `wall_seconds`. This
    excludes JVM startup, class loading, JIT warmup, and the 3 warmup
    iterations from the Java curve.

    C side uses `wall_seconds` since C ports run a single iteration per
    invocation, so wall_seconds is already the iteration time (plus a small
    process-startup tax that's negligible at default size).
    """
    import re
    heap_re = re.compile(_HEAP_RE_PATTERN)

    gc_data: dict[str, list[tuple[str, float, float]]] = defaultdict(list)
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "dacapo_iter_seconds" or r["median"] is None:
            continue
        m = heap_re.match(r["config"])
        if m:
            gc_name, heap_str = m.group(1), m.group(2)
            gc_data[gc_name].append((heap_str, r["median"], r["mad"] or 0.0))

    if not gc_data:
        return

    # C/C++ horizontal baselines (wall_seconds == iteration time for C).
    c_baselines: list[tuple[str, float]] = []
    canonical_c = ("c-glibc", "c-mimalloc", "c-jemalloc",
                   "c-O2-glibc", "c-O2-mimalloc", "c-O2-jemalloc")
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        cfg = r["config"]
        if baseline_kind == "cpp":
            if cfg.startswith("cpp-"):
                c_baselines.append((cfg, r["median"]))
        elif baseline_kind == "c":
            if cfg in canonical_c:
                c_baselines.append((cfg, r["median"]))
        else:
            if cfg in canonical_c or cfg.startswith("cpp-"):
                c_baselines.append((cfg, r["median"]))

    if baseline_kind == "cpp" and not c_baselines:
        return

    fig, ax = plt.subplots(figsize=(9, 5))
    heap_ticks = _heap_tick_pairs(gc_data)

    for gc_name, points in sorted(gc_data.items()):
        points.sort(key=lambda p: _parse_heap_bytes(p[0]))
        x_values = [_parse_heap_bytes(p[0]) / (1024**2) for p in points]
        medians = [p[1] for p in points]
        mads = [p[2] for p in points]
        ax.errorbar(x_values, medians, yerr=mads, marker="o", capsize=4,
                    label=f"java-{gc_name}", color=_config_color(f"java-{gc_name}"),
                    linewidth=1.5)

    seen: set[str] = set()
    for cfg, med in c_baselines:
        if cfg in seen:
            continue
        seen.add(cfg)
        ax.axhline(y=med, linestyle="--", linewidth=1, color=_config_color(cfg),
                   label=cfg, alpha=0.7)

    ax.set_xticks([b / (1024**2) for b, _ in heap_ticks])
    ax.set_xticklabels([label for _, label in heap_ticks], rotation=30, ha="right", fontsize=9)
    ax.set_xlabel("Heap size (-Xmx)", fontsize=10)
    ax.set_ylabel("Iteration time (s) — Java post-warmup, C single-iter", fontsize=10)
    ax.set_title(f"{bench} — Iteration time vs heap size (warmups excluded)",
                 fontsize=12, fontweight="bold")
    ax.legend(loc="best", fontsize=8, ncol=2)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    out_dir.mkdir(exist_ok=True)
    fig.savefig(out_dir / f"heap_sweep_iter{_suffix_for(baseline_kind)}.png", dpi=140)
    plt.close(fig)


def main() -> int:
    import argparse
    p = argparse.ArgumentParser()
    p.add_argument("results_dir", type=Path)
    p.add_argument("--sources", nargs="*", type=Path, default=None,
                   help="extra bundle dirs to merge (cross-experiment plots)")
    args = p.parse_args()
    render_all_plots(args.results_dir, sources=args.sources)
    print(f"Rendered plots to {args.results_dir}/plots/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
