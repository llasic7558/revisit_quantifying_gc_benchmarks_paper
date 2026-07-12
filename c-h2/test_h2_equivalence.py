# benchmarks/c-h2/test_h2_equivalence.py
"""Equivalence tests for c-h2 against DaCapo's original H2 transaction driver."""
import os
import json
import subprocess
from collections import defaultdict
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import BENCHMARKS_DIR, compile_java, load_tsv, save_diff_report, save_test_output


BENCHMARK_DIR = Path(__file__).parent
H2_BIN = BENCHMARK_DIR / os.environ.get("BINARY", "./h2").lstrip("./")
DERBY_TESTING_JAR = (
    BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "derby" / "derbyTesting.jar"
)

SIZE_SPECS = [
    ("small", 2, 400),
    ("default", 16, 100000),
]
TXN_TYPES = [
    ("stock_level", "Stock level"),
    ("order_status_by_name", "Order status by name"),
    ("order_status_by_id", "Order status by ID"),
    ("payment_by_name", "Payment by name"),
    ("payment_by_id", "Payment by ID"),
    ("delivery_schedule", "Delivery schedule"),
    ("new_order", "New order"),
    ("new_order_rollback", "New order rollback"),
]


def _ensure_c_binary():
    if not H2_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not H2_BIN.exists():
        pytest.skip("C h2 binary not found after make")


def _run_c_h2(size, tmp_path):
    _ensure_c_binary()
    scratch = tmp_path / f"scratch_{size}"
    state_path = tmp_path / f"state_{size}.json"
    result = subprocess.run(
        [str(H2_BIN), "-s", size, "-t", "1", "--output", str(scratch),
         "--state-stats", str(state_path)],
        capture_output=True,
        text=True,
        cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C h2 failed:\n{result.stderr}\n{result.stdout}")
    out_file = scratch / "h2.out0"
    if not out_file.exists():
        raise RuntimeError(f"C h2 did not produce {out_file}")
    if not state_path.exists():
        raise RuntimeError(f"C h2 did not produce {state_path}")
    return out_file, result.stdout, state_path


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
    return counts, result.stdout


def _parse_results(path):
    results = []
    for row in load_tsv(path):
        results.append((int(row["txn_id"]), row["txn_type"], row["result"]))
    return results


def _count_by_type(results):
    counts = defaultdict(int)
    for _, txn_type, _ in results:
        counts[txn_type] += 1
    return dict(counts)


@pytest.fixture(scope="module")
def c_results_by_size(tmp_path_factory):
    results = {}
    for size, _, _ in SIZE_SPECS:
        tmp = tmp_path_factory.mktemp(f"c_h2_{size}")
        out_path, stdout, state_path = _run_c_h2(size, tmp)
        results[size] = (_parse_results(out_path), out_path, stdout, state_path)
    return results


@pytest.fixture(scope="module")
def c_results_second(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_h2_2")
    out_path, _, state_path = _run_c_h2("small", tmp)
    return _parse_results(out_path), out_path, state_path


@pytest.fixture(scope="module")
def dacapo_oracles():
    return {size: _run_dacapo_txn_oracle(num_transactions)
            for size, _, num_transactions in SIZE_SPECS}


@pytest.fixture(scope="module", autouse=True)
def save_artifacts(c_results_by_size, dacapo_oracles, save_outputs):
    yield
    if not save_outputs:
        return
    report = ["=== c-h2 DaCapo Transaction Mix Report ==="]
    for size, _, _ in SIZE_SPECS:
        c, c_path, c_stdout, state_path = c_results_by_size[size]
        oracle_counts, oracle_stdout = dacapo_oracles[size]
        save_test_output(BENCHMARK_DIR, f"c_tpcc_results_{size}.tsv", c_path.read_text())
        save_test_output(BENCHMARK_DIR, f"c_tpcc_stdout_{size}.txt", c_stdout)
        save_test_output(BENCHMARK_DIR, f"c_state_stats_{size}.json", state_path.read_text())
        save_test_output(BENCHMARK_DIR, f"dacapo_txn_oracle_{size}.txt", oracle_stdout)

        c_counts = _count_by_type(c)
        report.append(f"[{size}] C transactions: {len(c)}")
        for c_name, java_name in TXN_TYPES:
            report.append(f"  {c_name}: C={c_counts.get(c_name, 0)}, DaCapo={oracle_counts.get(java_name, 0)}")
    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_size_uses_dacapo_input_shape(size, scale, num_transactions, c_results_by_size):
    c, _, stdout, _ = c_results_by_size[size]
    assert len(c) == num_transactions
    assert f"scale: {scale}" in stdout
    assert f"transactions: {num_transactions}" in stdout
    assert "SQLite-backed H2 database" in stdout


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_dacapo_transaction_mix(size, scale, num_transactions, dacapo_oracles, c_results_by_size):
    del scale, num_transactions
    c, _, _, _ = c_results_by_size[size]
    c_counts = _count_by_type(c)
    oracle_counts, _ = dacapo_oracles[size]
    for c_name, java_name in TXN_TYPES:
        assert c_counts.get(c_name, 0) == oracle_counts[java_name], (
            f"{size} {c_name}: C={c_counts.get(c_name, 0)}, DaCapo={oracle_counts[java_name]}"
        )


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_transaction_ids_are_contiguous(size, scale, num_transactions, c_results_by_size):
    del scale
    c, _, _, _ = c_results_by_size[size]
    assert [txn_id for txn_id, _, _ in c] == list(range(num_transactions))


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_new_order_rollback_bucket_results(size, scale, num_transactions, c_results_by_size):
    del scale, num_transactions
    c, _, _, _ = c_results_by_size[size]
    rollbacks = [result for _, txn_type, result in c if txn_type == "new_order_rollback"]
    assert len(rollbacks) > 0
    for result in rollbacks:
        parts = result.split(",")
        assert parts[-1] == "1"


@pytest.mark.parametrize("size,scale,num_transactions", SIZE_SPECS)
def test_state_stats_shape(size, scale, num_transactions, c_results_by_size):
    _, _, _, state_path = c_results_by_size[size]
    state = json.loads(state_path.read_text())
    assert state["engine"] == "sqlite"
    assert state["tables"]["warehouse"] == scale
    assert state["tables"]["district"] == state["tables"]["warehouse"] * 10
    assert state["tables"]["customer"] == state["tables"]["warehouse"] * 30000
    assert state["tables"]["item"] == 100000
    assert state["tables"]["stock"] == state["tables"]["warehouse"] * 100000
    assert state["tables"]["history"] >= state["tables"]["warehouse"] * 30000
    assert state["tables"]["orders"] >= state["tables"]["warehouse"] * 30000
    assert state["tables"]["order_line"] > state["tables"]["orders"] * 5
    assert len(state["hashes"]["customer"]) == 16
    assert len(state["hashes"]["stock"]) == 16
    assert num_transactions > 0


def test_small_determinism(c_results_by_size, c_results_second):
    _, path1, _, state1 = c_results_by_size["small"]
    _, path2, state2 = c_results_second
    assert path1.read_text() == path2.read_text()
    assert state1.read_text() == state2.read_text()


def test_output_dir_auto_created(tmp_path):
    _ensure_c_binary()
    output_dir = tmp_path / "nested" / "out"
    result = subprocess.run(
        [str(H2_BIN), "-s", "small", "-t", "1", "--output", str(output_dir)],
        capture_output=True,
        text=True,
        cwd=str(BENCHMARK_DIR),
    )
    assert result.returncode == 0, f"C h2 failed to auto-create output dir:\n{result.stderr}\n{result.stdout}"
    assert (output_dir / "h2.out0").exists()
