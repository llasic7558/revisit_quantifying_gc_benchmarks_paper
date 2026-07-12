# benchmarks/c-h2/test_h2_workload.py
"""Workload tests for c-h2 transaction counters and allocation profile."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR,
    compile_java,
    load_workload_stats,
    save_diff_report,
)


BENCHMARK_DIR = Path(__file__).parent
H2_BIN = BENCHMARK_DIR / "h2"
DERBY_TESTING_JAR = (
    BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "derby" / "derbyTesting.jar"
)
SIZE_SPECS = [
    ("small", 2, 400),
    ("default", 16, 100000),
]


def _ensure_c_binary():
    if not H2_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not H2_BIN.exists():
        pytest.skip("C h2 binary not found")


def _run_c_stats(size, tmp_path):
    _ensure_c_binary()
    stats_path = tmp_path / f"workload_stats_{size}.json"
    scratch = tmp_path / f"scratch_{size}"
    subprocess.run(
        [str(H2_BIN), "-s", size, "-t", "1", "--output", str(scratch),
         "--workload-stats", str(stats_path)],
        check=True,
        capture_output=True,
        cwd=str(BENCHMARK_DIR),
    )
    return stats_path


def _run_dacapo_txn_oracle(num_transactions):
    if not DERBY_TESTING_JAR.exists():
        pytest.skip(f"DaCapo derbyTesting.jar not found: {DERBY_TESTING_JAR}")
    src = BENCHMARK_DIR / "DaCapoH2TxnOracle.java"
    compile_java(src, classpath=str(DERBY_TESTING_JAR), outdir=BENCHMARK_DIR)
    cp = f"{BENCHMARK_DIR}:{DERBY_TESTING_JAR}"
    result = subprocess.run(
        ["java", "-cp", cp, "DaCapoH2TxnOracle", str(num_transactions)],
        capture_output=True,
        text=True,
        cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"DaCapo transaction oracle failed:\n{result.stderr}\n{result.stdout}")
    counts = {}
    for line in result.stdout.splitlines():
        name, count = line.rsplit("\t", 1)
        counts[name] = int(count)
    return counts


@pytest.fixture(scope="module")
def c_stats_by_size(tmp_path_factory):
    stats = {}
    for size, _, _ in SIZE_SPECS:
        tmp = tmp_path_factory.mktemp(f"c_h2_workload_{size}")
        stats[size] = load_workload_stats(_run_c_stats(size, tmp))
    return stats


@pytest.fixture(scope="module")
def dacapo_counts_by_size():
    return {size: _run_dacapo_txn_oracle(num_transactions)
            for size, _, num_transactions in SIZE_SPECS}


@pytest.fixture(scope="module")
def workload_report(c_stats_by_size, dacapo_counts_by_size, save_outputs):
    report = ["=== c-h2 Workload Report ==="]
    for size, _, num_transactions in SIZE_SPECS:
        c_stats = c_stats_by_size[size]
        counters = c_stats["counters"]
        dacapo_counts = dacapo_counts_by_size[size]
        report.extend([
            f"[{size}] transactions_executed: C={counters['transactions_executed']}, DaCapo={num_transactions}",
            f"[{size}] stock_levels: C={counters['stock_levels']}, DaCapo={dacapo_counts['Stock level']}",
            f"[{size}] order_status_by_name: C={counters['order_status_by_name']}, DaCapo={dacapo_counts['Order status by name']}",
            f"[{size}] order_status_by_id: C={counters['order_status_by_id']}, DaCapo={dacapo_counts['Order status by ID']}",
            f"[{size}] payment_by_name: C={counters['payment_by_name']}, DaCapo={dacapo_counts['Payment by name']}",
            f"[{size}] payment_by_id: C={counters['payment_by_id']}, DaCapo={dacapo_counts['Payment by ID']}",
            f"[{size}] delivery_schedule: C={counters['delivery_schedule']}, DaCapo={dacapo_counts['Delivery schedule']}",
            f"[{size}] new_order_normal: C={counters['new_order_normal']}, DaCapo={dacapo_counts['New order']}",
            f"[{size}] new_order_rollback: C={counters['new_order_rollback']}, DaCapo={dacapo_counts['New order rollback']}",
            f"[{size}] sqlite_memory: {c_stats['allocation']['total_bytes']} bytes",
        ])
    if save_outputs:
        save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)
    return report


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_workload_transactions_executed(size, scale, num_transactions, c_stats_by_size):
    del scale
    assert c_stats_by_size[size]["counters"]["transactions_executed"] == num_transactions


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_detailed_transaction_counters(size, scale, num_transactions, c_stats_by_size, dacapo_counts_by_size):
    del scale, num_transactions
    counters = c_stats_by_size[size]["counters"]
    dacapo_counts = dacapo_counts_by_size[size]
    expected = {
        "stock_levels": dacapo_counts["Stock level"],
        "order_status_by_name": dacapo_counts["Order status by name"],
        "order_status_by_id": dacapo_counts["Order status by ID"],
        "payment_by_name": dacapo_counts["Payment by name"],
        "payment_by_id": dacapo_counts["Payment by ID"],
        "delivery_schedule": dacapo_counts["Delivery schedule"],
        "new_order_normal": dacapo_counts["New order"],
        "new_order_rollback": dacapo_counts["New order rollback"],
    }
    for key, value in expected.items():
        assert counters[key] == value, f"{size} {key}: C={counters[key]}, DaCapo={value}"


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_aggregate_transaction_counters(size, scale, num_transactions, c_stats_by_size):
    del scale, num_transactions
    counters = c_stats_by_size[size]["counters"]
    assert counters["new_orders"] == counters["new_order_normal"] + counters["new_order_rollback"]
    assert counters["payments"] == counters["payment_by_name"] + counters["payment_by_id"]
    assert counters["order_status"] == counters["order_status_by_name"] + counters["order_status_by_id"]
    assert counters["deliveries"] == counters["delivery_schedule"]


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_sqlite_engine_reports_memory(size, scale, num_transactions, c_stats_by_size):
    del scale, num_transactions
    stats = c_stats_by_size[size]
    assert stats["engine"] == "sqlite"
    assert "sqlite_internal" in stats["allocation"]["size_distribution"]
    assert stats["allocation"]["total_bytes"] >= 0


def test_workload_report_generated(workload_report):
    assert len(workload_report) > 5
    assert any("sqlite_memory" in line for line in workload_report)
