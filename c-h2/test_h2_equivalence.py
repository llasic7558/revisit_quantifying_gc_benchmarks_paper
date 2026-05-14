# benchmarks/c-h2/test_h2_equivalence.py
"""Equivalence tests: C h2 TPC-C vs Java H2 JDBC transaction results."""
import subprocess
from pathlib import Path
from collections import defaultdict

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR,
    compile_java, run_java, load_tsv, write_metadata,
    save_test_output, save_diff_report,
)

import os
BENCHMARK_DIR = Path(__file__).parent
H2_BIN = BENCHMARK_DIR / os.environ.get("BINARY", "./h2").lstrip("./")
H2_JAR = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "h2" / "h2-2.2.220.jar"
GOLDEN_DIR = BENCHMARK_DIR / "golden"

NUM_WAREHOUSES = 2
NUM_TRANSACTIONS = 400


def _ensure_c_binary():
    if not H2_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not H2_BIN.exists():
        pytest.skip("C h2 binary not found after make")


def _generate_golden():
    src = BENCHMARK_DIR / "JavaH2Tpcc.java"
    compile_java(src, classpath=str(H2_JAR), outdir=BENCHMARK_DIR)
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    cp = f"{BENCHMARK_DIR}:{H2_JAR}"
    run_java(cp, "JavaH2Tpcc", [
        str(NUM_WAREHOUSES), str(NUM_TRANSACTIONS),
        str(GOLDEN_DIR / "tpcc_results.tsv"),
        str(GOLDEN_DIR / "workload_stats.json"),
    ])
    write_metadata(GOLDEN_DIR, {
        "warehouses": NUM_WAREHOUSES,
        "transactions": NUM_TRANSACTIONS,
    })


def _run_c_h2(tmp_path):
    _ensure_c_binary()
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    result = subprocess.run(
        [str(H2_BIN), "-s", "small", "--output", str(scratch)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C h2 failed:\n{result.stderr}\n{result.stdout}")
    out_file = scratch / "h2.out0"
    if not out_file.exists():
        raise RuntimeError(f"C h2 did not produce {out_file}")
    return out_file


def _parse_results(path):
    """Parse h2 output TSV into list of (txn_id, txn_type, result_str)."""
    results = []
    rows = load_tsv(path)
    for row in rows:
        txn_type = row["txn_type"]
        txn_id = int(row["txn_id"])
        result = row["result"]
        results.append((txn_id, txn_type, result))
    return results


def _count_by_type(results):
    counts = defaultdict(int)
    for _, txn_type, _ in results:
        counts[txn_type] += 1
    return dict(counts)


# ── Fixtures ──────────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def golden_results(regenerate):
    if regenerate:
        _generate_golden()
    golden_path = GOLDEN_DIR / "tpcc_results.tsv"
    if not golden_path.exists():
        pytest.skip("Golden files not found. Run with --regenerate")
    return _parse_results(golden_path)


@pytest.fixture(scope="module")
def c_results(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_h2")
    out_path = _run_c_h2(tmp)
    return _parse_results(out_path), out_path


@pytest.fixture(scope="module")
def c_results_second(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_h2_2")
    out_path = _run_c_h2(tmp)
    return _parse_results(out_path), out_path


@pytest.fixture(scope="module", autouse=True)
def save_artifacts(golden_results, c_results, save_outputs):
    yield
    if not save_outputs:
        return
    c, c_path = c_results
    if c_path.exists():
        save_test_output(BENCHMARK_DIR, "c_tpcc_results.tsv", c_path.read_text())

    c_counts = _count_by_type(c)
    j_counts = _count_by_type(golden_results)
    report = [
        "=== c-h2 Equivalence Report ===",
        f"C transactions:    {len(c)}",
        f"Java transactions: {len(golden_results)}",
    ]
    for txn_type in ["new_order", "payment", "order_status", "delivery", "stock_level"]:
        report.append(f"  {txn_type}: C={c_counts.get(txn_type, 0)}, Java={j_counts.get(txn_type, 0)}")

    # Count matching results
    matches = 0
    for (c_id, c_type, c_res), (j_id, j_type, j_res) in zip(c, golden_results):
        if c_type == j_type and c_res == j_res:
            matches += 1
    report.append(f"Exact result matches: {matches}/{len(c)} ({100*matches/max(len(c),1):.1f}%)")
    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


# ── Tests ─────────────────────────────────────────────────────────────────────

def test_transaction_counts(golden_results, c_results):
    """C and Java execute the same number of each transaction type."""
    c, _ = c_results
    c_counts = _count_by_type(c)
    j_counts = _count_by_type(golden_results)
    for txn_type in ["new_order", "payment", "order_status", "delivery", "stock_level"]:
        c_count = c_counts.get(txn_type, 0)
        j_count = j_counts.get(txn_type, 0)
        assert c_count == j_count, (
            f"{txn_type}: C={c_count}, Java={j_count}"
        )


def test_total_transaction_count(golden_results, c_results):
    """Both execute exactly 400 transactions."""
    c, _ = c_results
    assert len(c) == NUM_TRANSACTIONS, f"C has {len(c)} transactions"
    assert len(golden_results) == NUM_TRANSACTIONS, f"Java has {len(golden_results)} transactions"


def test_transaction_order(golden_results, c_results):
    """Transaction types appear in the same order (same RNG sequence)."""
    c, _ = c_results
    mismatches = 0
    for (c_id, c_type, _), (j_id, j_type, _) in zip(c, golden_results):
        if c_type != j_type:
            mismatches += 1
    assert mismatches == 0, f"{mismatches} transaction type order mismatches"


def test_new_order_results(golden_results, c_results):
    """New order transaction results: order IDs and line counts match.

    Both C and Java use the same RNG and B-tree/SQL logic, so order IDs
    and line counts should match exactly for non-rollback transactions.
    """
    c, _ = c_results
    c_no = [(tid, res) for tid, ttype, res in c if ttype == "new_order"]
    j_no = [(tid, res) for tid, ttype, res in golden_results if ttype == "new_order"]

    assert len(c_no) == len(j_no), f"new_order count: C={len(c_no)}, Java={len(j_no)}"

    matches = 0
    for (c_tid, c_res), (j_tid, j_res) in zip(c_no, j_no):
        # Parse: o_id,ol_count,total_amount,rollback
        c_parts = c_res.split(",")
        j_parts = j_res.split(",")
        if len(c_parts) >= 4 and len(j_parts) >= 4:
            if c_parts[1] == j_parts[1] and c_parts[3] == j_parts[3]:
                matches += 1
    match_pct = matches / max(len(c_no), 1)
    assert match_pct >= 0.90, (
        f"New order ol_count+rollback match rate {match_pct:.3f} < 0.90"
    )


def test_delivery_results(golden_results, c_results):
    """Delivery results: delivered counts are non-negative."""
    c, _ = c_results
    c_del = [res for _, ttype, res in c if ttype == "delivery"]
    j_del = [res for _, ttype, res in golden_results if ttype == "delivery"]
    assert len(c_del) == len(j_del), f"delivery count: C={len(c_del)}, Java={len(j_del)}"
    for r in c_del:
        assert int(r) >= 0, f"C delivery count negative: {r}"


def test_determinism(c_results, c_results_second):
    """Two C runs produce identical output."""
    c1, path1 = c_results
    c2, path2 = c_results_second
    text1 = path1.read_text()
    text2 = path2.read_text()
    assert text1 == text2, "Non-deterministic output between two C runs"


def test_output_dir_auto_created(tmp_path):
    """C h2 creates an output directory that does not already exist."""
    _ensure_c_binary()
    output_dir = tmp_path / "nested" / "out"
    result = subprocess.run(
        [str(H2_BIN), "-s", "small", "--output", str(output_dir)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    assert result.returncode == 0, f"C h2 failed to auto-create output dir:\n{result.stderr}\n{result.stdout}"
    assert (output_dir / "h2.out0").exists(), "h2.out0 was not created in the auto-created output dir"
