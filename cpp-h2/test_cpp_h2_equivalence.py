# benchmarks/cpp-h2/test_cpp_h2_equivalence.py
"""Equivalence tests for cpp-h2: byte-identical to c-h2, matching the DaCapo oracle.

Primary gate: cpp-h2's h2.out0 and state-stats JSON must be byte-identical (up to the
`engine` label) to c-h2's output at both `small` and `default` DaCapo sizes. This
validates that the idiomatic C++ port (Tpcc/Schema/Transactions/StateStats/H2) is a
faithful re-expression of the C reference, not just a workload-shaped lookalike.
"""
import json
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import BENCHMARKS_DIR, compile_java, load_tsv

BENCH_DIR = Path(__file__).parent
CPP_BIN = BENCH_DIR.parent / "build" / "cpp-h2" / "cpp_h2"
C_BIN = BENCH_DIR.parent / "c-h2" / "h2"
DERBY_JAR = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "derby" / "derbyTesting.jar"

SIZES = [("small", 2, 400), ("default", 16, 100000)]

TXN_TYPES = {
    "stock_level": "Stock level",
    "order_status_by_name": "Order status by name",
    "order_status_by_id": "Order status by ID",
    "payment_by_name": "Payment by name",
    "payment_by_id": "Payment by ID",
    "delivery_schedule": "Delivery schedule",
    "new_order": "New order",
    "new_order_rollback": "New order rollback",
}


def _ensure(bin_path):
    if not bin_path.exists():
        pytest.skip(f"binary not built: {bin_path}")


def _run(binary, size, tmp, cwd):
    out = tmp / "out"
    state = tmp / "state.json"
    result = subprocess.run(
        [str(binary), "-s", size, "-t", "1", "--output", str(out), "--state-stats", str(state)],
        capture_output=True, text=True, cwd=str(cwd),
    )
    if result.returncode != 0:
        raise RuntimeError(f"{binary} failed:\n{result.stderr}\n{result.stdout}")
    out_file = out / "h2.out0"
    if not out_file.exists():
        raise RuntimeError(f"{binary} did not produce {out_file}")
    if not state.exists():
        raise RuntimeError(f"{binary} did not produce {state}")
    return out_file, state, result.stdout


@pytest.fixture(scope="module")
def runs(tmp_path_factory):
    _ensure(CPP_BIN)
    _ensure(C_BIN)
    data = {}
    for size, wh, n in SIZES:
        ct = tmp_path_factory.mktemp(f"c_{size}")
        pt = tmp_path_factory.mktemp(f"cpp_{size}")
        c_out, c_state, c_stdout = _run(C_BIN, size, ct, BENCH_DIR.parent / "c-h2")
        p_out, p_state, p_stdout = _run(CPP_BIN, size, pt, BENCH_DIR)
        data[size] = dict(
            c_out=c_out, c_state=c_state, c_stdout=c_stdout,
            p_out=p_out, p_state=p_state, p_stdout=p_stdout,
            n=n, wh=wh,
        )
    return data


@pytest.mark.parametrize("size,wh,n", SIZES)
def test_output_byte_identical_to_c(size, wh, n, runs):
    """PRIMARY gate: cpp-h2's transaction-result TSV must be byte-identical to c-h2's."""
    d = runs[size]
    cpp_text = d["p_out"].read_text()
    c_text = d["c_out"].read_text()
    assert cpp_text == c_text, f"{size}: h2.out0 differs from c-h2"


@pytest.mark.parametrize("size,wh,n", SIZES)
def test_state_stats_byte_identical_to_c(size, wh, n, runs):
    """Final-state table counts, aggregates, and ordered hashes must match c-h2 exactly."""
    d = runs[size]
    c = json.loads(d["c_state"].read_text())
    p = json.loads(d["p_state"].read_text())
    # "engine" is a label and may legitimately differ; the actual state must not.
    assert p["tables"] == c["tables"], f"{size}: tables differ"
    assert p["aggregates"] == c["aggregates"], f"{size}: aggregates differ"
    assert p["hashes"] == c["hashes"], f"{size}: hashes differ"


@pytest.mark.parametrize("size,wh,n", SIZES)
def test_row_count_and_ids(size, wh, n, runs):
    rows = list(load_tsv(runs[size]["p_out"]))
    assert len(rows) == n
    assert [int(r["txn_id"]) for r in rows] == list(range(n))


def test_dacapo_oracle_counts(runs):
    if not DERBY_JAR.exists():
        pytest.skip(f"derbyTesting.jar not found: {DERBY_JAR}")
    src = BENCH_DIR.parent / "c-h2" / "DaCapoH2TxnOracle.java"
    compile_java(src, classpath=str(DERBY_JAR), outdir=BENCH_DIR.parent / "c-h2")
    for size, wh, n in SIZES:
        res = subprocess.run(
            ["java", "-cp", f"{BENCH_DIR.parent / 'c-h2'}:{DERBY_JAR}", "DaCapoH2TxnOracle", str(n)],
            capture_output=True, text=True,
        )
        if res.returncode != 0:
            raise RuntimeError(f"DaCapoH2TxnOracle failed:\n{res.stderr}\n{res.stdout}")
        oracle = {}
        for line in res.stdout.splitlines():
            name, count = line.rsplit("\t", 1)
            oracle[name] = int(count)
        counts = defaultdict(int)
        for r in load_tsv(runs[size]["p_out"]):
            counts[r["txn_type"]] += 1
        for cpp_name, java_name in TXN_TYPES.items():
            assert counts.get(cpp_name, 0) == oracle[java_name], (
                f"{size} {cpp_name}: cpp={counts.get(cpp_name, 0)}, DaCapo={oracle[java_name]}"
            )


def test_determinism(tmp_path):
    _ensure(CPP_BIN)
    a = tmp_path / "a"
    b = tmp_path / "b"
    o1, s1, _ = _run(CPP_BIN, "small", a, BENCH_DIR)
    o2, s2, _ = _run(CPP_BIN, "small", b, BENCH_DIR)
    assert o1.read_text() == o2.read_text()
    assert s1.read_text() == s2.read_text()
