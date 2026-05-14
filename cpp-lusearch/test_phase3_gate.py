"""Phase 3 four-way gate: cpp-lusearch on Java-built dacapo_small index
diffed against the Java reference TopDocs TSV.

Status as of Phase 3 Task 12: KNOWN FAILING.

The cpp-common Phase 2 read-side codec stack is wired around Lucene95Codec.
The dacapo_small fixture (DaCapo lusearch's bundled index-default/) was
built by an earlier DaCapo release and uses an older codec format
(Lucene94-era field infos format). When LuceneSegmentReader::open
constructs a Lucene95Codec and asks it to open the segment, the codec
reads the wrong wire-format bytes and the BlockTreeTermsReader produces
no terms — every docFreq() returns 0, every search returns 0 hits.

Diagnosis (Phase 3 Task 12 debug binaries):
  numDocs=6000 segments=1
  docFreq(contents,jaagsiekte)=0
  docFreq(contents,Jaagsiekte)=0
  docFreq(contents,the)=0       <-- even stop words: 0 hits

This means the gate is structurally failing, not a tokenization mismatch.

Fix path (deferred to Phase 4 or a Phase 3 follow-up):
  1. Either add a Lucene94 backward-codec branch to cpp-common (port the
     Lucene94 field infos format reader) so the cpp readers can open
     pre-Lucene95 indexes, OR
  2. Regenerate the dacapo_small fixture with a current Lucene 9.7.x
     IndexWriter so it uses the format Phase 2 readers handle.

This pytest stays in the tree as the gate's contract; once Phase 4 lands
the codec fix, this test should flip green without further changes.
"""
import math
import pathlib
import shutil
import subprocess
import sys

import pytest

THIS_FILE     = pathlib.Path(__file__).resolve()
BENCHMARKS    = THIS_FILE.parents[1]
FIXTURE_DIR   = BENCHMARKS / "cpp-lusearch" / "test_fixtures"
INDEX_DIR     = FIXTURE_DIR / "dacapo_small"
QUERIES_DIR   = FIXTURE_DIR / "dacapo_small_queries"
JAVA_TSV      = FIXTURE_DIR / "dacapo_small.java.expected.tsv"
CPP_LUSEARCH  = BENCHMARKS / "cpp-lusearch" / "cpp_lusearch"
CPP_OUT_DIR   = BENCHMARKS / "build" / "cpp-lusearch" / "_phase3_out"

SCORE_EPS_REL = 1e-3
SCORE_EPS_ABS = 1e-4


@pytest.fixture(scope="module")
def cpp_output():
    if not CPP_LUSEARCH.exists():
        pytest.skip(f"cpp_lusearch binary not built at {CPP_LUSEARCH}")
    if not INDEX_DIR.exists():
        pytest.skip(f"dacapo_small fixture missing at {INDEX_DIR}")
    if not QUERIES_DIR.exists() or not list(QUERIES_DIR.glob("query0000.txt")):
        pytest.skip(f"dacapo_small_queries directory missing/empty at {QUERIES_DIR}")
    if not JAVA_TSV.exists():
        pytest.skip(f"java expected tsv missing at {JAVA_TSV}")

    if CPP_OUT_DIR.exists():
        shutil.rmtree(CPP_OUT_DIR)
    CPP_OUT_DIR.mkdir(parents=True, exist_ok=True)

    # cpp-lusearch CLI: -i <index> -Q <queries-dir> -q <num-sets>
    #                   -o <out-dir> -n <topN> -t <threads>
    proc = subprocess.run(
        [str(CPP_LUSEARCH),
         "-i", str(INDEX_DIR),
         "--queries", str(QUERIES_DIR),
         "--field", "contents",
         "-q", "8",
         "-o", str(CPP_OUT_DIR),
         "-n", "10",
         "-t", "1"],
        check=False, capture_output=True, text=True,
    )
    if proc.returncode != 0:
        sys.stderr.write("cpp_lusearch stdout:\n" + proc.stdout + "\n")
        sys.stderr.write("cpp_lusearch stderr:\n" + proc.stderr + "\n")
        pytest.fail(f"cpp_lusearch exited {proc.returncode}")
    cpp_tsv = CPP_OUT_DIR / "lusearch.out0"
    if not cpp_tsv.exists():
        pytest.fail("cpp_lusearch did not produce lusearch.out0")
    return cpp_tsv


def _read_tsv(path):
    rows = []
    with path.open() as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                continue
            parts = line.split("\t")
            if len(parts) != 5:
                continue
            qf, term, rank_s, did_s, score_s = parts
            try:
                rank = int(rank_s)
            except ValueError:
                continue
            if rank == 0:
                continue
            try:
                did = int(did_s) if did_s else -1
                score = float(score_s) if score_s else 0.0
            except ValueError:
                continue
            rows.append({"qf": qf, "term": term, "rank": rank,
                         "doc_id": did, "score": score})
    return rows


def test_phase3_gate(cpp_output):
    cpp_rows  = _read_tsv(cpp_output)
    java_rows = _read_tsv(JAVA_TSV)

    sys.stderr.write(
        f"Gate stats: cpp_rows={len(cpp_rows)} java_rows={len(java_rows)}\n"
    )

    if not cpp_rows:
        pytest.fail(
            f"cpp-lusearch returned no hits across all queries. "
            f"Likely a codec/format mismatch in LuceneSegmentReader. "
            f"java_rows={len(java_rows)}"
        )

    # Top-K per (term, rank): doc_id agreement.
    cpp_pos  = {(r["term"], r["rank"]): r["doc_id"] for r in cpp_rows}
    java_pos = {(r["term"], r["rank"]): r["doc_id"] for r in java_rows}
    common_keys = set(cpp_pos) & set(java_pos)
    matching = sum(1 for k in common_keys if cpp_pos[k] == java_pos[k])
    overlap = matching / max(len(java_pos), 1)
    sys.stderr.write(
        f"Doc-id overlap on common (term, rank): "
        f"{matching}/{len(java_pos)} = {overlap:.2%}\n"
    )

    # Score agreement on common matching pairs.
    score_failures = []
    for k in sorted(common_keys):
        c = next(r for r in cpp_rows  if (r["term"], r["rank"]) == k)
        j = next(r for r in java_rows if (r["term"], r["rank"]) == k)
        if c["doc_id"] != j["doc_id"]:
            continue
        if not math.isclose(c["score"], j["score"],
                            rel_tol=SCORE_EPS_REL, abs_tol=SCORE_EPS_ABS):
            score_failures.append(
                f"{k} doc={c['doc_id']}: cpp={c['score']:.6f} java={j['score']:.6f}"
            )

    if score_failures:
        sys.stderr.write("First 20 score mismatches:\n" +
                         "\n".join(score_failures[:20]) + "\n")
        sys.stderr.write(f"Total score mismatches: {len(score_failures)}\n")

    assert overlap >= 0.5, (
        f"top-K doc_id overlap below 50%: {overlap:.2%} "
        f"({matching}/{len(java_pos)})"
    )
    assert not score_failures, (
        f"{len(score_failures)} (term, rank, doc) pairs disagree on score"
    )
