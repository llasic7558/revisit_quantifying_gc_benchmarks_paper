# benchmarks/c-lusearch/test_equivalence.py
"""Strict default-size equivalence: C lusearch vs Java Lucene BM25 results."""
import json
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java, load_tsv, sha256_file, write_metadata,
    save_test_output, save_diff_report,
)

import os
BENCHMARK_DIR = Path(__file__).parent
LUSEARCH_BIN = BENCHMARK_DIR / os.environ.get("BINARY", "./lusearch").lstrip("./")
LUINDEX_DIR = BENCHMARKS_DIR / "c-luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
QUERY_DIR = BENCHMARK_DIR / "data" / "queries"
INPUT_FILES = (
    DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md",
    DACAPO_DATA / "luindex" / "enwiki-abydos-copleston.md",
)
DEFAULT_QUERY_SETS = 2048

SCORE_ABS_ERROR_MAX = 1e-5


def _fnv1a64(path):
    h = 0xCBF29CE484222325
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(8192), b""):
            for b in chunk:
                h ^= b
                h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return f"{h:016x}"


def _line_count(path):
    with open(path, "rb") as f:
        return sum(1 for _ in f)


def _ensure_matching_index(tmp_path):
    """Build a fresh default c-luindex index matching the Java reference."""
    missing = [path for path in INPUT_FILES if not path.exists()]
    if missing:
        pytest.skip(f"Default input file(s) not found: {missing}")

    subprocess.run(["make", "-C", str(LUINDEX_DIR)], check=True, capture_output=True)
    luindex_bin = LUINDEX_DIR / "luindex"
    if not luindex_bin.exists():
        pytest.skip("Cannot build c-luindex")

    index_dir = tmp_path / "index"
    result = subprocess.run(
        [str(luindex_bin), "-s", "default", "--output", str(index_dir)],
        check=False, capture_output=True, text=True, cwd=str(LUINDEX_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"c-luindex failed:\n{result.stderr}\n{result.stdout}")

    _assert_index_matches_reference(index_dir)
    return index_dir


def _assert_index_matches_reference(index_dir):
    meta_path = index_dir / "index.meta.json"
    index_bin = index_dir / "index.bin"
    norms_bin = index_dir / "norms.bin"
    if not index_bin.exists() or not norms_bin.exists():
        raise AssertionError(f"Missing generated index files under {index_dir}")
    if not meta_path.exists():
        raise AssertionError(f"Missing index metadata: {meta_path}")

    meta = json.loads(meta_path.read_text())
    assert meta.get("format") == "c-luindex-index-v1"
    assert meta.get("size") == "default"
    assert meta.get("num_docs") == sum(_line_count(path) for path in INPUT_FILES)
    inputs = meta.get("inputs", [])
    assert len(inputs) == len(INPUT_FILES)
    for actual, expected in zip(inputs, INPUT_FILES):
        assert actual["bytes"] == expected.stat().st_size
        assert actual["fnv1a64"] == _fnv1a64(expected)


def _ensure_c_binary():
    """Ensure C lusearch binary is built."""
    if not LUSEARCH_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not LUSEARCH_BIN.exists():
        pytest.skip("C lusearch binary not found after make")


def _ensure_lucene_lib():
    """Ensure Lucene JARs are in lib/."""
    if not LUCENE_LIB.exists() or not list(LUCENE_LIB.glob("*.jar")):
        LUCENE_LIB.mkdir(parents=True, exist_ok=True)
        for pattern in ["lucene-core-*.jar", "lucene-backward-codecs-*.jar"]:
            for jar in DACAPO_LUCENE_JARS.glob(pattern):
                (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())


def _golden_path(num_sets):
    return GOLDEN_DIR / f"search_results_default_{num_sets}.tsv"


def _generate_golden(num_sets):
    """Run Java LuceneSearcher to produce a query-count-specific golden TSV."""
    _ensure_lucene_lib()
    missing = [path for path in INPUT_FILES if not path.exists()]
    if missing:
        pytest.skip(f"Default input file(s) not found: {missing}")
    if not QUERY_DIR.exists():
        pytest.skip(f"Query directory not found: {QUERY_DIR}")

    src = BENCHMARK_DIR / "LuceneSearcher.java"
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    run_java(cp, "LuceneSearcher", [
        os.pathsep.join(str(path) for path in INPUT_FILES),
        str(QUERY_DIR), str(num_sets),
        str(_golden_path(num_sets)), "10",
    ])
    write_metadata(GOLDEN_DIR, {
        "size": "default",
        "input_sha256": {
            path.name: sha256_file(path) for path in INPUT_FILES
        },
        "num_query_sets": num_sets,
        "search_results": _golden_path(num_sets).name,
    })


def _run_c_lusearch(tmp_path, index_dir, num_sets):
    """Run C lusearch and return path to output file."""
    _ensure_c_binary()
    _assert_index_matches_reference(index_dir)
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    result = subprocess.run(
        [str(LUSEARCH_BIN), "--index", str(index_dir),
         "--queries", str(QUERY_DIR), "-q", str(num_sets),
         "-t", "1", "--output", str(scratch)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C lusearch failed:\n{result.stderr}\n{result.stdout}")
    out_file = scratch / "lusearch.out0"
    if not out_file.exists():
        raise RuntimeError(f"C lusearch did not produce {out_file}")
    return out_file


def _parse_c_results(out_path):
    """Parse C output into ordered per-query result blocks."""
    results = []
    current_key = None
    current_hits = None
    with open(out_path) as f:
        for line in f:
            line = line.rstrip("\n")
            parts = line.split("\t")
            if len(parts) < 3:
                continue
            # TSV: query_file, term, rank[, doc_id, score]
            key = (parts[0], parts[1].lower())
            rank = int(parts[2])
            if key != current_key:
                current_key = key
                current_hits = []
                results.append({
                    "query_file": parts[0],
                    "term": parts[1].lower(),
                    "hits": current_hits,
                })
            if rank == 0:
                continue
            else:
                doc_id = int(parts[3])
                score = float(parts[4])
                current_hits.append((rank, doc_id, score))
    return results


def _parse_java_results(tsv_path):
    """Parse Java TSV into ordered per-query result blocks."""
    results = []
    rows = load_tsv(tsv_path)
    current_key = None
    current_results = []

    for row in rows:
        key = (row["query_file"], row["term"].lower())
        rank_str = row["rank"]

        if key != current_key:
            if current_key is not None:
                results.append({
                    "query_file": current_key[0],
                    "term": current_key[1],
                    "hits": current_results,
                })
            current_key = key
            current_results = []

        if rank_str == "0" or not rank_str:
            pass  # no hits
        else:
            doc_id = int(row["doc_id"])
            score = float(row["score"])
            rank = int(rank_str)
            current_results.append((rank, doc_id, score))

    if current_key is not None:
        results.append({
            "query_file": current_key[0],
            "term": current_key[1],
            "hits": current_results,
        })

    return results


# ── Fixtures ──────────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def num_query_sets():
    return DEFAULT_QUERY_SETS


@pytest.fixture(scope="module")
def golden_results(regenerate, num_query_sets):
    if regenerate:
        _generate_golden(num_query_sets)
    golden_path = _golden_path(num_query_sets)
    if not golden_path.exists():
        pytest.skip(f"Golden file not found: {golden_path}. Run with --regenerate")
    return _parse_java_results(golden_path)


@pytest.fixture(scope="module")
def c_results(tmp_path_factory, num_query_sets):
    tmp = tmp_path_factory.mktemp("c_lusearch")
    index_dir = _ensure_matching_index(tmp)
    out_path = _run_c_lusearch(tmp, index_dir, num_query_sets)
    return _parse_c_results(out_path), out_path, index_dir


@pytest.fixture(scope="module")
def paired_terms(golden_results, c_results):
    """Ordered C/Java per-query result streams."""
    c, _, index_dir = c_results
    return {
        "c": c,
        "java": golden_results,
        "index_dir": index_dir,
    }


@pytest.fixture(scope="module", autouse=True)
def save_artifacts(paired_terms, c_results, save_outputs):
    yield
    if not save_outputs:
        return
    c, c_path, index_dir = c_results
    data = paired_terms

    # Save C results
    if c_path.exists():
        save_test_output(BENCHMARK_DIR, "c_search_results.tsv", c_path.read_text())
    meta_path = index_dir / "index.meta.json"
    if meta_path.exists():
        save_test_output(BENCHMARK_DIR, "index.meta.json", meta_path.read_text())

    # Save diff
    lines = ["query_index\tquery_file\tterm\tstatus\tdetail"]
    for i, (c_row, j_row) in enumerate(zip(data["c"], data["java"])):
        status = "ok"
        detail = ""
        if (c_row["query_file"], c_row["term"]) != (j_row["query_file"], j_row["term"]):
            status = "query_mismatch"
            detail = f"c={c_row['query_file']}:{c_row['term']} java={j_row['query_file']}:{j_row['term']}"
        elif [h[:2] for h in c_row["hits"]] != [h[:2] for h in j_row["hits"]]:
            status = "hits_mismatch"
            detail = f"c={c_row['hits'][:3]} java={j_row['hits'][:3]}"
        lines.append(f"{i}\t{j_row['query_file']}\t{j_row['term']}\t{status}\t{detail}")
    save_test_output(BENCHMARK_DIR, "diff_search.tsv", "\n".join(lines))

    # Save report
    total = min(len(data["c"]), len(data["java"]))
    exact_docs = sum(
        1 for c_row, j_row in zip(data["c"], data["java"])
        if [h[:2] for h in c_row["hits"]] == [h[:2] for h in j_row["hits"]]
    )
    report = [
        "=== c-lusearch Equivalence Report ===",
        f"Java queries:       {len(data['java'])}",
        f"C queries:          {len(data['c'])}",
        f"Compared queries:   {total}",
        f"Exact ranked docs:  {exact_docs}/{total}",
        f"Index metadata:     {index_dir / 'index.meta.json'}",
    ]
    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


# ── Tests ─────────────────────────────────────────────────────────────────────

def test_query_count(paired_terms):
    """C processes the exact same number of query terms as Java."""
    data = paired_terms
    assert len(data["c"]) == len(data["java"])


def test_index_provenance_rejects_mismatched_metadata(tmp_path):
    """Validation must fail before comparison if index provenance is wrong."""
    index_dir = tmp_path / "bad_index"
    index_dir.mkdir()
    (index_dir / "index.bin").write_bytes(b"not-a-real-index")
    (index_dir / "norms.bin").write_bytes(b"not-real-norms")
    (index_dir / "index.meta.json").write_text(json.dumps({
        "format": "c-luindex-index-v1",
        "num_docs": 1,
        "inputs": [{
            "path": str(INPUT_FILES[0]),
            "bytes": INPUT_FILES[0].stat().st_size,
            "fnv1a64": _fnv1a64(INPUT_FILES[0]),
        }],
    }))

    with pytest.raises(AssertionError):
        _assert_index_matches_reference(index_dir)


def test_query_sequence_exact(paired_terms):
    """C searches the same ordered query stream as Java."""
    data = paired_terms
    for i, (c_row, j_row) in enumerate(zip(data["c"], data["java"])):
        assert (c_row["query_file"], c_row["term"]) == (j_row["query_file"], j_row["term"]), (
            f"query {i}: C searched {c_row['query_file']}:{c_row['term']} "
            f"but Java searched {j_row['query_file']}:{j_row['term']}"
        )


def test_hit_miss_exact(paired_terms):
    """Every query must agree on hit vs miss."""
    data = paired_terms
    for i, (c_row, j_row) in enumerate(zip(data["c"], data["java"])):
        assert bool(c_row["hits"]) == bool(j_row["hits"]), (
            f"query {i} {j_row['query_file']}:{j_row['term']} hit/miss differs: "
            f"C={len(c_row['hits'])} Java={len(j_row['hits'])}"
        )


def test_top10_ranked_docs_exact(paired_terms):
    """Every query must return the same ordered top-N doc IDs."""
    data = paired_terms
    for i, (c_row, j_row) in enumerate(zip(data["c"], data["java"])):
        c_rank_docs = [(rank, doc_id) for rank, doc_id, _ in c_row["hits"]]
        j_rank_docs = [(rank, doc_id) for rank, doc_id, _ in j_row["hits"]]
        assert c_rank_docs == j_rank_docs, (
            f"query {i} {j_row['query_file']}:{j_row['term']} ranked docs differ: "
            f"C={c_rank_docs[:10]} Java={j_rank_docs[:10]}"
        )


def test_score_proximity(paired_terms):
    """BM25 scores for matching ranked hits must agree after six-decimal output."""
    data = paired_terms
    compared = 0
    for i, (c_row, j_row) in enumerate(zip(data["c"], data["java"])):
        for c_hit, j_hit in zip(c_row["hits"], j_row["hits"]):
            compared += 1
            assert c_hit[0] == j_hit[0] and c_hit[1] == j_hit[1]
            assert abs(c_hit[2] - j_hit[2]) <= SCORE_ABS_ERROR_MAX, (
                f"query {i} {j_row['query_file']}:{j_row['term']} "
                f"rank {j_hit[0]} doc {j_hit[1]} score differs: "
                f"C={c_hit[2]:.6f} Java={j_hit[2]:.6f}"
            )
    assert compared > 0
