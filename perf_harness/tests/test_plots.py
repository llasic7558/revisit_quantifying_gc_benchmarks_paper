"""Tests that the plot generators emit expected files."""
import json
from pathlib import Path
import pytest
from perf_harness.plots import _config_sort_key, _rss_label, _select_native_rss_rows, render_all_plots


def _write_min_bundle(tmp_path: Path, rows: list[dict]) -> Path:
    bundle = tmp_path / "bundle"
    bundle.mkdir(parents=True, exist_ok=True)
    with (bundle / "raw.jsonl").open("w") as f:
        for r in rows:
            f.write(json.dumps(r) + "\n")
    (bundle / "run_info.txt").write_text('{"cpu_model": "x86_64-test"}')
    return bundle


def _make_row(bench: str, config: str, wall: float, trial: int = 1) -> dict:
    return {
        "benchmark": bench, "config": config, "lang": "c", "size": "default",
        "trial": trial, "status": "ok", "exit_code": 0, "dropped": False,
        "wall_seconds": wall, "peak_rss_kb": 100_000,
        "perf": {}, "rss_curve": [], "stdout_tail": "", "stderr_tail": "",
    }


def test_exec_time_by_opt_plot_is_generated(tmp_path):
    rows = []
    for opt in ("O0", "O1", "O2", "O3"):
        for alloc in ("glibc", "mimalloc", "jemalloc"):
            for trial in range(2):
                rows.append(_make_row("lusearch", f"c-{opt}-{alloc}", 1.0 + trial * 0.01))
        for trial in range(2):
            rows.append(_make_row("lusearch", f"c-{opt}-asan", 3.5))
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/lusearch/exec_time_by_opt.png").exists()


def test_allocator_deepdive_plot_is_generated(tmp_path):
    rows = []
    for bench in ("luindex", "lusearch"):
        for opt in ("O2", "O3"):
            for alloc in ("glibc", "mimalloc", "jemalloc"):
                for trial in range(2):
                    rows.append(_make_row(bench, f"c-{opt}-{alloc}", 1.0 + trial * 0.01))
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/allocator_deepdive.png").exists()


def test_asan_overhead_plot_is_generated(tmp_path):
    rows = []
    for bench in ("lusearch", "luindex"):
        for opt in ("O0", "O2"):
            for trial in range(2):
                rows.append(_make_row(bench, f"c-{opt}-glibc", 1.0))
                rows.append(_make_row(bench, f"c-{opt}-asan", 3.0))
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/asan_overhead.png").exists()


def test_heap_sweep_dacapo_normalized_plot_is_generated(tmp_path):
    """H&B-faithful: dacapo_iter_seconds normalized to c-glibc wall_seconds."""
    rows = []
    # C baseline (lang=c, has wall_seconds, no dacapo_iter_seconds)
    for trial in range(2):
        rows.append(_make_row("luindex", "c-O2-glibc", 10.0, trial))
        rows.append(_make_row("luindex", "c-O2-mimalloc", 9.8, trial))
    # Java heap sweep with dacapo_iter_seconds populated
    for gc in ("g1", "parallel"):
        for hs, dac in [("128m", 14.0), ("256m", 12.0), ("512m", 11.0), ("1g", 10.5)]:
            for trial in range(2):
                row = _make_row("luindex", f"java-{gc}-Xmx{hs}", dac + 2.0, trial)
                row["lang"] = "java"
                row["dacapo_iter_seconds"] = dac
                rows.append(row)
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/luindex/heap_sweep_dacapo_normalized.png").exists()


def test_rss_focus_plot_is_generated(tmp_path):
    rows = []
    for cfg, rss in (
        ("c-glibc", 96_000),
        ("c-mimalloc", 72_000),
        ("c-jemalloc", 73_000),
        ("cpp-glibc", 22_000),
        ("cpp-mimalloc", 21_500),
        ("cpp-jemalloc", 22_500),
        ("java-g1-Xmx64m", 220_000),
        ("java-g1-Xmx128m", 250_000),
        ("java-parallel-Xmx64m", 170_000),
        ("java-serial-Xmx64m", 160_000),
        ("java-zgc-Xmx128m", 430_000),
    ):
        row = _make_row("lusearch", cfg, 1.0)
        row["lang"] = "java" if cfg.startswith("java-") else ("cpp" if cfg.startswith("cpp-") else "c")
        row["dacapo_iter_seconds"] = 2.0 if cfg.startswith("java-") else None
        row["rss_curve"] = [[0, 8_000], [1_000_000_000, rss], [2_000_000_000, rss]]
        rows.append(row)
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/lusearch/rss_over_time.png").exists()
    assert (bundle / "plots/overview_rss_lusearch.png").exists()
    rss_only_bundle = _write_min_bundle(tmp_path / "rss_only", rows)
    render_all_plots(rss_only_bundle, rss_only=True)
    assert (rss_only_bundle / "plots/lusearch/rss_over_time.png").exists()


def test_biojava_rss_uses_only_cpp_a3_for_cpp_port():
    rows = []
    for cfg in (
        "c-glibc",
        "c-mimalloc",
        "c-jemalloc",
        "cpp-a1-glibc",
        "cpp-a1-mimalloc",
        "cpp-a1-jemalloc",
        "cpp-a3-glibc",
        "cpp-a3-mimalloc",
        "cpp-a3-jemalloc",
    ):
        row = _make_row("biojava", cfg, 1.0)
        row["rss_curve"] = [[0, 8_000], [1_000_000_000, 20_000]]
        rows.append(row)

    selected = {r["config"] for r in _select_native_rss_rows("biojava", rows)}
    assert "cpp-a1-glibc" not in selected
    assert {"cpp-a3-glibc", "cpp-a3-mimalloc", "cpp-a3-jemalloc"}.issubset(selected)
    assert _rss_label("cpp-a3-glibc") == "cpp-glibc"


def test_multi_bundle_merges_rows(tmp_path):
    rows_a = [_make_row("xalan", "c-O2-glibc", 1.0, t) for t in range(2)]
    rows_b = [_make_row("xalan", f"java-g1-Xmx{h}", 2.0, t)
              for h in ("128m", "256m") for t in range(2)]
    bundle_a = _write_min_bundle(tmp_path / "a", rows_a)
    bundle_b = _write_min_bundle(tmp_path / "b", rows_b)
    out = tmp_path / "out"
    out.mkdir()
    from perf_harness.plots import render_all_plots
    render_all_plots(out, sources=[bundle_a, bundle_b])
    assert (out / "plots/xalan/heap_sweep.png").exists()


def test_arch_mismatch_rejected(tmp_path):
    a = _write_min_bundle(tmp_path / "a", [_make_row("x", "c-O2-glibc", 1.0)])
    b = a.parent.parent / "b" / "bundle"
    b.parent.mkdir()
    b.mkdir()
    (b / "raw.jsonl").write_text(json.dumps(_make_row("x", "java-g1", 1.0)) + "\n")
    (b / "run_info.txt").write_text('{"cpu_model": "aarch64-graviton"}')
    out = tmp_path / "out"
    out.mkdir()
    from perf_harness.plots import render_all_plots
    with pytest.raises(ValueError, match="CPU"):
        render_all_plots(out, sources=[a, b])


def test_java_heap_configs_sort_by_heap_size():
    configs = [
        "java-zgc-Xmx1200m",
        "java-zgc-Xmx250m",
        "java-zgc-Xmx800m",
        "java-g1-Xmx116m",
        "java-g1-Xmx29m",
        "java-g1-Xmx87m",
    ]
    assert sorted(configs, key=_config_sort_key) == [
        "java-g1-Xmx29m",
        "java-g1-Xmx87m",
        "java-g1-Xmx116m",
        "java-zgc-Xmx250m",
        "java-zgc-Xmx800m",
        "java-zgc-Xmx1200m",
    ]
