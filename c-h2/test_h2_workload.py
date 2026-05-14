# benchmarks/c-h2/test_h2_workload.py
"""Workload equivalence tests: C h2 vs Java H2 operation counts and allocation profiles."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR,
    compile_java, run_java, load_workload_stats, write_metadata,
    assert_counter_match, assert_allocation_nontrivial,
    generate_allocation_report, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
H2_BIN = BENCHMARK_DIR / "h2"
H2_JAR = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "h2" / "h2-2.2.220.jar"
GOLDEN_DIR = BENCHMARK_DIR / "golden"

C_ADVANTAGES = [
    "No 16-byte object header per table row",
    "Fixed-size char arrays vs Java String (header + char[] + length)",
    "Stack-allocated transaction result structs",
    "B-tree nodes hold inline data vs Java boxed keys + Object values",
    "No JDBC layer overhead (PreparedStatement, ResultSet objects)",
    "No SQL parsing overhead",
]


def _ensure_c_binary():
    if not H2_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not H2_BIN.exists():
        pytest.skip("C h2 binary not found")


def _generate_java_stats():
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "JavaH2Tpcc.java"
    compile_java(src, classpath=str(H2_JAR), outdir=BENCHMARK_DIR)
    cp = f"{BENCHMARK_DIR}:{H2_JAR}"
    run_java(cp, "JavaH2Tpcc", [
        "2", "400",
        str(GOLDEN_DIR / "tpcc_results.tsv"),
        str(GOLDEN_DIR / "workload_stats.json"),
    ])


def _run_c_stats(tmp_path):
    _ensure_c_binary()
    stats_path = tmp_path / "workload_stats.json"
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    subprocess.run(
        [str(H2_BIN), "-s", "small", "--output", str(scratch),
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
    tmp = tmp_path_factory.mktemp("c_h2_workload")
    return load_workload_stats(_run_c_stats(tmp))


@pytest.fixture(scope="module")
def workload_report(c_stats, java_stats, save_outputs):
    report = generate_allocation_report(c_stats, java_stats, C_ADVANTAGES)
    if save_outputs:
        save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)
    return report


# ── Workload tests ────────────────────────────────────────────────────────────

def test_workload_transactions_executed(c_stats, java_stats):
    """Both execute the same total number of transactions."""
    assert_counter_match(c_stats, java_stats, "transactions_executed", tolerance=0.0)


def test_workload_new_orders(c_stats, java_stats):
    """Same number of new order transactions."""
    assert_counter_match(c_stats, java_stats, "new_orders", tolerance=0.0)


def test_workload_payments(c_stats, java_stats):
    """Same number of payment transactions."""
    assert_counter_match(c_stats, java_stats, "payments", tolerance=0.0)


def test_workload_order_status(c_stats, java_stats):
    """Same number of order status transactions."""
    assert_counter_match(c_stats, java_stats, "order_status", tolerance=0.0)


def test_workload_deliveries(c_stats, java_stats):
    """Same number of delivery transactions."""
    assert_counter_match(c_stats, java_stats, "deliveries", tolerance=0.0)


def test_workload_stock_levels(c_stats, java_stats):
    """Same number of stock level transactions."""
    assert_counter_match(c_stats, java_stats, "stock_levels", tolerance=0.0)


def test_workload_rows_inserted(c_stats, java_stats):
    """Rows inserted within ±10%."""
    assert_counter_match(c_stats, java_stats, "rows_inserted", tolerance=0.10)


def test_workload_rows_updated(c_stats, java_stats):
    """Rows updated within ±10%."""
    assert_counter_match(c_stats, java_stats, "rows_updated", tolerance=0.10)


# ── Allocation tests ─────────────────────────────────────────────────────────

def test_allocation_nontrivial_c(c_stats):
    """C performs substantial allocation work."""
    assert_allocation_nontrivial(c_stats, min_allocs=10000, min_bytes=1_000_000)


def test_allocation_report_generated(workload_report):
    """Workload report generated with content."""
    assert len(workload_report) > 5
    assert any("Allocation" in line for line in workload_report)
