# benchmarks/c-lusearch/test_lusearch_workload.py
"""Workload equivalence tests: C lusearch vs Java Lucene BM25 search operation counts."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java, load_workload_stats, sha256_file, write_metadata,
    assert_counter_match, assert_allocation_nontrivial,
    generate_allocation_report, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
LUSEARCH_BIN = BENCHMARK_DIR / "lusearch"
LUINDEX_DIR = BENCHMARKS_DIR / "c-luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
QUERY_DIR = BENCHMARK_DIR / "data" / "queries"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

NUM_QUERY_SETS = 8  # small preset

C_ADVANTAGES = [
    "No 16-byte object header per allocation",
    "Stack-allocated ScoredDoc arrays vs Java heap-allocated ScoreDoc objects",
    "Direct binary search on sorted array vs Java TreeMap abstraction",
    "Per-query collector reuse vs Java fresh allocation per query",
    "No TermQuery/TopDocs wrapper objects",
]


def _ensure_matching_index(tmp_path):
    if not INPUT_FILE.exists():
        pytest.skip(f"Input not found: {INPUT_FILE}")
    subprocess.run(["make", "-C", str(LUINDEX_DIR)], check=True, capture_output=True)
    index_dir = tmp_path / "index"
    result = subprocess.run(
        [str(LUINDEX_DIR / "luindex"), "--linedoc", str(INPUT_FILE), "--output", str(index_dir)],
        check=False, capture_output=True, text=True, cwd=str(LUINDEX_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"c-luindex failed:\n{result.stderr}\n{result.stdout}")
    if not (index_dir / "index.bin").exists() or not (index_dir / "norms.bin").exists():
        pytest.skip("matching c-luindex index was not generated")
    return index_dir


def _ensure_c_binary():
    if not LUSEARCH_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not LUSEARCH_BIN.exists():
        pytest.skip("C lusearch binary not found")


def _ensure_lucene_lib():
    if not LUCENE_LIB.exists() or not list(LUCENE_LIB.glob("*.jar")):
        LUCENE_LIB.mkdir(parents=True, exist_ok=True)
        for pattern in ["lucene-core-*.jar", "lucene-backward-codecs-*.jar"]:
            for jar in DACAPO_LUCENE_JARS.glob(pattern):
                (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())


def _generate_java_stats():
    _ensure_lucene_lib()
    if not INPUT_FILE.exists():
        pytest.skip(f"Input not found: {INPUT_FILE}")
    if not QUERY_DIR.exists():
        pytest.skip(f"Query dir not found: {QUERY_DIR}")
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "LuceneSearcher.java"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    run_java(cp, "LuceneSearcher", [
        str(INPUT_FILE), str(QUERY_DIR), str(NUM_QUERY_SETS),
        str(GOLDEN_DIR / "search_results.tsv"), "10",
        str(GOLDEN_DIR / "workload_stats.json"),
    ])


def _run_c_stats(tmp_path):
    _ensure_c_binary()
    index_dir = _ensure_matching_index(tmp_path)
    stats_path = tmp_path / "workload_stats.json"
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    subprocess.run(
        [str(LUSEARCH_BIN), "--index", str(index_dir),
         "--queries", str(QUERY_DIR), "-q", str(NUM_QUERY_SETS),
         "-t", "1", "--output", str(scratch),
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
    tmp = tmp_path_factory.mktemp("c_lusearch_workload")
    return load_workload_stats(_run_c_stats(tmp))


@pytest.fixture(scope="module")
def workload_report(c_stats, java_stats, save_outputs):
    report = generate_allocation_report(c_stats, java_stats, C_ADVANTAGES)
    if save_outputs:
        save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)
    return report


# ── Workload tests ────────────────────────────────────────────────────────────

def test_workload_queries_executed(c_stats, java_stats):
    """Both execute the same number of queries."""
    assert_counter_match(c_stats, java_stats, "queries_executed", tolerance=0.0)


def test_workload_terms_looked_up(c_stats, java_stats):
    """Both look up the same number of terms."""
    assert_counter_match(c_stats, java_stats, "terms_looked_up", tolerance=0.0)


def test_workload_documents_scored(c_stats, java_stats):
    """Both score the same number of matching documents."""
    assert_counter_match(c_stats, java_stats, "documents_scored", tolerance=0.0)


def test_workload_results_collected(c_stats, java_stats):
    """Both collect the same number of top-N results."""
    assert_counter_match(c_stats, java_stats, "results_collected", tolerance=0.0)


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
    assert len(workload_report) > 5, "Workload report is too short"
    assert any("Allocation" in line for line in workload_report)
