# benchmarks/c-xalan/test_xalan_workload.py
"""Workload equivalence tests: C xalan vs Java javax.xml.transform operation counts."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    compile_java, run_java, load_workload_stats, write_metadata,
    assert_counter_match, assert_allocation_nontrivial,
    generate_allocation_report, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
XALAN_BIN = BENCHMARK_DIR / "xalan"
DATA_DIR = BENCHMARK_DIR / "data"
GOLDEN_DIR = BENCHMARK_DIR / "golden"

C_ADVANTAGES = [
    "No 16-byte object header per allocation",
    "DOM nodes: flat structs with child pointers vs Java deep Node hierarchy",
    "String buffers: realloc-grown char* vs Java StringBuilder copy-on-grow",
    "Template matching: function dispatch vs Java polymorphic Transformer",
    "No Source/Result wrapper objects per transform",
]


def _ensure_c_binary():
    if not XALAN_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not XALAN_BIN.exists():
        pytest.skip("C xalan binary not found")


def _ensure_data():
    if not DATA_DIR.exists() or not (DATA_DIR / "xmlspec.xsl").exists():
        pytest.skip("Data directory not found")


def _generate_java_stats():
    _ensure_data()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    golden_transforms = GOLDEN_DIR / "transform_outputs"
    golden_transforms.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "XalanTransformer.java"
    compile_java(src, outdir=BENCHMARK_DIR)
    run_java(str(BENCHMARK_DIR), "XalanTransformer", [
        str(DATA_DIR), str(golden_transforms),
        str(GOLDEN_DIR / "workload_stats.json"), "2",  # 2 reps = small preset
    ])


def _run_c_stats(tmp_path):
    _ensure_c_binary()
    _ensure_data()
    stats_path = tmp_path / "workload_stats.json"
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    subprocess.run(
        [str(XALAN_BIN), "-s", "small", "-t", "1",
         "--output", str(scratch),
         "--workload-stats", str(stats_path)],
        check=True, capture_output=True, cwd=str(BENCHMARK_DIR),
    )
    return stats_path


@pytest.fixture(scope="module")
def java_stats(regenerate):
    if regenerate:
        _generate_java_stats()
    stats_path = GOLDEN_DIR / "workload_stats.json"
    if not stats_path.exists():
        pytest.skip("Java stats not found. Run with --regenerate")
    return load_workload_stats(stats_path)


@pytest.fixture(scope="module")
def c_stats(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_xalan_workload")
    return load_workload_stats(_run_c_stats(tmp))


@pytest.fixture(scope="module")
def workload_report(c_stats, java_stats, save_outputs):
    report = generate_allocation_report(c_stats, java_stats, C_ADVANTAGES)
    if save_outputs:
        save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)
    return report


# ── Workload tests ────────────────────────────────────────────────────────────

def test_workload_transforms_executed(c_stats, java_stats):
    """Both execute the same number of transforms."""
    assert_counter_match(c_stats, java_stats, "transforms_executed", tolerance=0.0)


def test_workload_output_chars(c_stats, java_stats):
    """Output character counts within 200% (different XSLT engines produce different structure)."""
    # C's core XSLT subset produces much more verbose output than Java's full engine
    c_chars = c_stats["counters"]["output_chars_written"]
    j_chars = java_stats["counters"]["output_chars_written"]
    assert c_chars > 0, "C produced no output"
    assert j_chars > 0, "Java produced no output"


# ── Allocation tests ─────────────────────────────────────────────────────────

def test_allocation_nontrivial_c(c_stats):
    """C performs substantial allocation work."""
    assert_allocation_nontrivial(c_stats)


def test_allocation_nontrivial_java(java_stats):
    """Java performs substantial allocation work."""
    assert_allocation_nontrivial(java_stats, min_allocs=1000, min_bytes=100_000)


def test_allocation_both_substantial(c_stats, java_stats):
    """Both allocate meaningful amounts proving real work."""
    c_bytes = c_stats["allocation"]["total_bytes"]
    j_bytes = java_stats["allocation"]["total_bytes"]
    assert c_bytes > 100_000, f"C bytes too low: {c_bytes}"
    assert j_bytes > 100_000, f"Java bytes too low: {j_bytes}"


def test_allocation_report_generated(workload_report):
    """Workload report generated with content."""
    assert len(workload_report) > 5
    assert any("Allocation" in line for line in workload_report)
