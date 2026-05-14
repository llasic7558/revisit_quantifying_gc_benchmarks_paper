"""Direct c-lusearch vs DaCapo Lucene output comparison.

Runs Java LuceneSearcher live and compares TSV output against C lusearch.
Skips gracefully if Java, Lucene JARs, or DaCapo data unavailable.
"""
import subprocess
import pytest
from pathlib import Path
from collections import defaultdict

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java,
)

BENCHMARK_DIR = Path(__file__).parent
LUSEARCH_BIN = BENCHMARK_DIR / "lusearch"
LUINDEX_DIR = BENCHMARKS_DIR / "c-luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
QUERY_DIR = BENCHMARK_DIR / "data" / "queries"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

NUM_SETS = 10


def _parse_tsv_by_term(text):
    """Parse TSV into {term_lower: set_of_doc_ids}."""
    hits = defaultdict(set)
    misses = set()
    for line in text.strip().splitlines():
        parts = line.split("\t")
        if len(parts) < 3:
            continue
        term = parts[1].lower() if len(parts) > 1 else parts[0].lower()
        rank = parts[2] if len(parts) > 2 else "0"
        if rank == "0":
            misses.add(term)
        else:
            doc_id = parts[3] if len(parts) > 3 else ""
            hits[term].add(doc_id)
    return hits, misses


def _java_available():
    try:
        subprocess.run(["java", "-version"], capture_output=True, timeout=10)
        return True
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return False


requires_java = pytest.mark.skipif(not _java_available(), reason="Java not available")
requires_data = pytest.mark.skipif(not INPUT_FILE.exists(), reason="DaCapo data not found")
requires_binary = pytest.mark.skipif(not LUSEARCH_BIN.exists(), reason="c-lusearch not built")


@pytest.fixture(scope="module")
def java_output(tmp_path_factory):
    LUCENE_LIB.mkdir(parents=True, exist_ok=True)
    for pattern in ["lucene-core-*.jar", "lucene-backward-codecs-*.jar"]:
        for jar in DACAPO_LUCENE_JARS.glob(pattern):
            dest = LUCENE_LIB / jar.name
            if not dest.exists():
                dest.write_bytes(jar.read_bytes())
    src = BENCHMARK_DIR / "LuceneSearcher.java"
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    tmp = tmp_path_factory.mktemp("java_lusearch")
    out_tsv = tmp / "search_results.tsv"
    run_java(cp, "LuceneSearcher", [
        str(INPUT_FILE), str(QUERY_DIR), str(NUM_SETS),
        str(out_tsv), "10",
    ])
    return out_tsv.read_text()


@pytest.fixture(scope="module")
def c_output(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_lusearch")
    scratch = tmp / "scratch"
    scratch.mkdir()
    result = subprocess.run(
        [str(LUSEARCH_BIN), "--index", str(LUINDEX_DIR / "index"),
         "--queries", str(QUERY_DIR), "-q", str(NUM_SETS),
         "-t", "1", "--output", str(scratch)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    assert result.returncode == 0, f"C lusearch failed: {result.stderr}"
    return (scratch / "lusearch.out0").read_text()


@requires_java
@requires_data
@requires_binary
def test_hit_miss_agreement(c_output, java_output):
    """Same terms produce hits vs misses in both implementations."""
    c_hits, c_misses = _parse_tsv_by_term(c_output)
    j_hits, j_misses = _parse_tsv_by_term(java_output)
    all_c = set(c_hits.keys()) | c_misses
    all_j = set(j_hits.keys()) | j_misses
    common = all_c & all_j
    if not common:
        pytest.skip("No common terms")
    agree = sum(1 for t in common if (t in c_hits) == (t in j_hits))
    ratio = agree / len(common)
    assert ratio >= 0.80, f"Hit/miss agreement {ratio:.2%} < 80%"


@requires_java
@requires_data
@requires_binary
def test_top_doc_overlap(c_output, java_output):
    """Top-ranked documents overlap for common hit terms."""
    c_hits, _ = _parse_tsv_by_term(c_output)
    j_hits, _ = _parse_tsv_by_term(java_output)
    common_hit_terms = set(c_hits.keys()) & set(j_hits.keys())
    if not common_hit_terms:
        pytest.skip("No common hit terms")
    overlaps = []
    for term in common_hit_terms:
        union = c_hits[term] | j_hits[term]
        inter = c_hits[term] & j_hits[term]
        overlaps.append(len(inter) / max(len(union), 1))
    avg = sum(overlaps) / len(overlaps)
    assert avg >= 0.35, f"Average doc overlap {avg:.2%} < 35%"
