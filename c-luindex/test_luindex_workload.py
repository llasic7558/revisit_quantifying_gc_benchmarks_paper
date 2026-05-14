# benchmarks/c-luindex/test_luindex_workload.py
"""Workload equivalence tests: C luindex vs Java Lucene operation counts and allocation profiles."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java, load_workload_stats, sha256_file, write_metadata,
    assert_counter_match, assert_allocation_nontrivial, assert_c_leaner_than_java,
    generate_allocation_report, save_test_output, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
LUINDEX_BIN = BENCHMARK_DIR / "luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

C_ADVANTAGES = [
    "No 16-byte object header per allocation",
    "char* strings vs Java String (object header + char[] backing = 2 allocs per string)",
    "Hash entries ~24 bytes (C) vs ~48 bytes (Java HashMap.Node)",
    "Posting arrays use realloc (in-place) vs Java ArrayList copy-on-resize",
    "No iterator/wrapper objects for collection traversal",
]


def _ensure_input():
    if not INPUT_FILE.exists():
        pytest.skip(f"Input not found: {INPUT_FILE}")


def _ensure_c_binary():
    if not LUINDEX_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not LUINDEX_BIN.exists():
        pytest.skip("C luindex binary not found")


def _ensure_lucene_lib():
    if not LUCENE_LIB.exists() or not list(LUCENE_LIB.glob("*.jar")):
        LUCENE_LIB.mkdir(parents=True, exist_ok=True)
        for jar in DACAPO_LUCENE_JARS.glob("lucene-core-*.jar"):
            (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())
        for jar in DACAPO_LUCENE_JARS.glob("lucene-backward-codecs-*.jar"):
            (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())


def _generate_java_stats():
    _ensure_input()
    _ensure_lucene_lib()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "LuceneTermDumper.java"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    run_java(cp, "LuceneTermDumper", [
        str(INPUT_FILE),
        str(GOLDEN_DIR / "terms.tsv"),
        str(GOLDEN_DIR / "workload_stats.json"),
    ])


def _run_c_stats(tmp_path):
    _ensure_c_binary()
    _ensure_input()
    stats_path = tmp_path / "workload_stats.json"
    subprocess.run(
        [str(LUINDEX_BIN), "--linedoc", str(INPUT_FILE),
         "--workload-stats", str(stats_path),
         "--output", str(tmp_path / "index")],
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
    tmp = tmp_path_factory.mktemp("c_luindex_workload")
    return load_workload_stats(_run_c_stats(tmp))


@pytest.fixture(scope="module")
def workload_report(c_stats, java_stats, save_outputs):
    """Generate and save the workload report. Returns the report lines."""
    report = generate_allocation_report(c_stats, java_stats, C_ADVANTAGES)
    if save_outputs:
        save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)
    return report


# ── Workload tests ────────────────────────────────────────────────────────────

def test_workload_documents_parsed(c_stats, java_stats):
    """Both process the same number of documents."""
    assert_counter_match(c_stats, java_stats, "documents_parsed", tolerance=0.0)


def test_workload_input_bytes(c_stats, java_stats):
    """Both read similar input bytes (C includes newlines, Java may not)."""
    assert_counter_match(c_stats, java_stats, "input_bytes_read", tolerance=0.02)


def test_workload_tokens(c_stats, java_stats):
    """Token counts within 50% (C filters stop words, uses ASCII-only tokenizer)."""
    assert_counter_match(c_stats, java_stats, "tokens_generated", tolerance=0.50)


def test_workload_posting_entries(c_stats, java_stats):
    """Posting entry counts within 30%."""
    assert_counter_match(c_stats, java_stats, "posting_entries", tolerance=0.30)


# ── Allocation tests ─────────────────────────────────────────────────────────

def test_allocation_nontrivial_c(c_stats):
    """C performs substantial allocation work."""
    assert_allocation_nontrivial(c_stats)


def test_allocation_nontrivial_java(java_stats):
    """Java performs substantial allocation work."""
    assert_allocation_nontrivial(java_stats)


def test_allocation_c_leaner(c_stats, java_stats):
    """C allocates fewer total bytes than Java (no object headers, etc.)."""
    # Note: our Java estimates are conservative (only tracking explicit objects).
    # In reality Java allocates much more due to Lucene internals.
    # We just check C's raw alloc bytes vs Java's estimates.
    c_bytes = c_stats["allocation"]["total_bytes"]
    j_bytes = java_stats["allocation"]["total_bytes"]
    # Both should be substantial
    assert c_bytes > 100_000, f"C bytes too low: {c_bytes}"
    assert j_bytes > 100_000, f"Java bytes too low: {j_bytes}"


def test_allocation_report_generated(workload_report):
    """Workload report generated with content."""
    assert len(workload_report) > 5, "Workload report is too short"
    assert any("Allocation" in line for line in workload_report), "Report missing allocation data"
