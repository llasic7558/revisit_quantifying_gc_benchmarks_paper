"""Phase 9 four-way round-trip equivalence gate.

Cells:
    J/J     dacapo-luindex.jar  + DumpTopDocs.java
    J/cpp   dacapo-luindex.jar  + cpp-lusearch --key-by-path
    cpp/J   cpp-luindex         + DumpTopDocs.java
    cpp/cpp cpp-luindex         + cpp-lusearch --key-by-path

The Phase 9 EXIT GATE is per-pair-equivalence (six pairs, all four
cells must mutually agree on the §7.3 comparison rules).

Result rows are matched by canonical doc identifier `path`, NOT docID
(docIDs differ between the Java-Lucene writer and the cpp-luindex
writer because internal doc ordering depends on insertion-time
buffering decisions).

Comparison rules (per design spec §7.3, retuned in Task 9):
    - Top-K overlap at K=10 = 100% for 1-term queries with no boundary ties.
    - Per-query BM25 score deltas within tolerances calibrated on real data.
    - Tie-breaking reorders permitted only when scores agree within 1e-6.
"""
from __future__ import annotations

import os
import subprocess
from collections import defaultdict
from pathlib import Path

import pytest

REPO_ROOT      = Path(__file__).resolve().parents[1]
BENCHMARK_DIR  = Path(__file__).resolve().parent
# Prefer build-release/ when present (for fair-perf measurements); fall back
# to build/ (the historical Debug-build path). RUNTIME_OUTPUT_DIRECTORY no
# longer points at the source tree, so binaries live under <build_dir>/<subdir>/.
BUILD_DIR_RELEASE = REPO_ROOT / "build-release"
BUILD_DIR_DEBUG   = REPO_ROOT / "build"
DACAPO_CORPUS  = REPO_ROOT / "dacapo-23.11-MR2-chopin" / "dat" / "luindex"
# Use the DaCapo-bundled Lucene jars (matches java_reference/build.sh). The
# c-lusearch/lib directory only carries lucene-core + lucene-backward-codecs,
# but DumpTopDocs needs lucene-queryparser as well.
LUCENE_LIB     = REPO_ROOT / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "lucene"
JAVA_REF_OUT   = BENCHMARK_DIR / "java_reference" / "out"
QUERIES_FILE   = BENCHMARK_DIR / "test_fixtures" / "queries_phase9.txt"


def _resolve_build_dir() -> Path:
    """Pick the build dir whose cpp_luindex binary exists; prefer build-release."""
    for cand in (BUILD_DIR_RELEASE, BUILD_DIR_DEBUG):
        if (cand / "cpp-luindex" / "cpp_luindex").exists():
            return cand
    # Neither built yet — default to build/ so _ensure_cpp_binaries() will
    # produce a Debug binary on demand (back-compat).
    return BUILD_DIR_DEBUG


BUILD_DIR      = _resolve_build_dir()
CPP_LUINDEX    = BUILD_DIR / "cpp-luindex"  / "cpp_luindex"
CPP_LUSEARCH   = BUILD_DIR / "cpp-lusearch" / "cpp_lusearch"

TOP_K          = 10


# ── Tolerances (retuned in Task 9 against real Phase-9 data) ──────────────────
#
# Phase 9 calibration (2026-04-27) on the canonical DaCapo small corpus
# observed bit-exact agreement (avg_overlap=1.0, max_score_err=0.0) across all
# five non-trivial pairs (n_terms=2555, n_pairs=2455 each). See
# PHASE9_CALIBRATION.md for the full table and methodology. We hold a small
# nonzero envelope rather than asserting bit-exact equality so that:
#   (a) inadvertent FP-mode flips on Linux measurement hosts are not gated as
#       regressions if they remain within IEEE-754 BM25 reasonable noise, and
#   (b) tokenization-edge-case drift surfaces immediately if introduced.
# These are an order of magnitude tighter than c-luindex's 89862ca baseline
# (HIT_MISS_AGREEMENT_MIN=0.40, TOP10_OVERLAP_MIN=0.08, SCORE_REL_ERROR_MAX=1.50).

# "Same pair" = writer fixed, only reader varies (J/J vs J/cpp; cpp/J vs cpp/cpp).
SAME_PAIR_TOP_K_OVERLAP_MIN     = 0.99
SAME_PAIR_SCORE_REL_ERROR_MAX   = 1e-4

# "Cross pair" = writer varies (J/J vs cpp/J, J/J vs cpp/cpp, J/cpp vs cpp/cpp).
# Allowed slightly more headroom for indexer-side FP / segment-ordering drift.
CROSS_TOP_K_OVERLAP_MIN         = 0.95
CROSS_SCORE_REL_ERROR_MAX       = 1e-3

TIE_SCORE_EPSILON               = 1e-6   # tie-break reorders permitted within this score delta

# Legacy aliases retained so any existing references continue to resolve while
# T10 migrates fully to the SAME_PAIR_* / CROSS_* names.
TOP_K_OVERLAP_MIN     = SAME_PAIR_TOP_K_OVERLAP_MIN
SCORE_REL_ERROR_MAX   = SAME_PAIR_SCORE_REL_ERROR_MAX


# ── DaCapo corpus (Phase 9 default = small canonical subset) ──────────────────

def _corpus_files(size: str) -> list[Path]:
    if size == "small":
        # Single canonical file is enough at small scale (matches the cpp-lusearch
        # equivalence harness convention).
        return [DACAPO_CORPUS / "enwiki-anarchism-abydos.md"]
    if size == "default":
        return sorted(DACAPO_CORPUS.glob("enwiki-*"))
    raise ValueError(f"unsupported size: {size}")


# ── Build helpers ─────────────────────────────────────────────────────────────

def _ensure_java_reference():
    """javac the Phase 9 Java tools."""
    classes = JAVA_REF_OUT / "DaCapoIndexBuilder.class"
    if not classes.exists():
        subprocess.run(
            ["bash", str(BENCHMARK_DIR / "java_reference" / "build.sh")],
            check=True, capture_output=True,
        )
    if not classes.exists():
        pytest.skip("Java reference compilation failed")


def _ensure_cpp_binaries():
    """cmake-build cpp_luindex + cpp_lusearch."""
    for tgt in ("cpp_luindex", "cpp_lusearch"):
        subprocess.run(
            ["cmake", "--build", str(BUILD_DIR), "-j", "--target", tgt],
            check=True, capture_output=True,
        )
    for bin_path in (CPP_LUINDEX, CPP_LUSEARCH):
        if not bin_path.exists():
            pytest.skip(f"missing build artifact: {bin_path}")


def _classpath() -> str:
    jars = sorted(LUCENE_LIB.glob("*.jar"))
    if not jars:
        pytest.skip(f"no Lucene jars at {LUCENE_LIB}")
    return ":".join([str(JAVA_REF_OUT)] + [str(j) for j in jars])


# ── Cell runners ──────────────────────────────────────────────────────────────

def _build_index_java(corpus: list[Path], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["java", "-cp", _classpath(), "DaCapoIndexBuilder", str(out_dir),
         *[str(p) for p in corpus]],
        check=True, capture_output=True,
    )

def _build_index_cpp(corpus: list[Path], out_dir: Path) -> None:
    out_dir.mkdir(parents=True, exist_ok=True)
    cmd = [str(CPP_LUINDEX), "--output", str(out_dir),
           "--linedoc", *[str(p) for p in corpus]]
    subprocess.run(cmd, check=True, capture_output=True)

def _search_java(index_dir: Path, out_tsv: Path) -> None:
    out_tsv.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["java", "-cp", _classpath(), "DumpTopDocs",
         str(index_dir), str(QUERIES_FILE), str(out_tsv)],
        check=True, capture_output=True,
    )

def _search_cpp(index_dir: Path, out_tsv: Path) -> None:
    """Run cpp-lusearch with --key-by-path and rewrite its lusearch.out0 to out_tsv."""
    scratch = out_tsv.parent / (out_tsv.stem + "_scratch")
    scratch.mkdir(parents=True, exist_ok=True)
    # Wrap the Phase 9 single-file query list into a directory layout
    # (cpp-lusearch's loadQuerySets expects a directory of `queryNNNN.txt`
    # files; verified empirically in T7 — plain `q0.txt` is rejected silently).
    # Stash inside out_tsv.parent (a tmp_path scratch dir) so we never pollute
    # the test_fixtures tree across runs.
    qd = out_tsv.parent / "queries_dir"
    if not qd.exists():
        qd.mkdir(parents=True, exist_ok=True)
        (qd / "query0.txt").write_text(QUERIES_FILE.read_text())
    subprocess.run(
        [str(CPP_LUSEARCH), "-i", str(index_dir), "--queries", str(qd),
         # cpp-lusearch defaults to `body`; the DaCapo schema (mirrored in
         # DaCapoIndexBuilder.java) uses `contents`.
         "--field", "contents",
         "--key-by-path", "-t", "1", "-q", "1",
         "-o", str(scratch)],
        check=True, capture_output=True,
    )
    src = scratch / "lusearch.out0"
    if not src.exists():
        raise RuntimeError(f"cpp-lusearch produced no output at {src}")
    out_tsv.write_text(src.read_text())


# ── TSV parsing ───────────────────────────────────────────────────────────────

def _parse_tsv(path: Path) -> dict[str, list[tuple[int, str, float]]]:
    """Return {term: [(rank, path, score), ...]}; zero-hit terms map to []."""
    results: dict[str, list[tuple[int, str, float]]] = defaultdict(list)
    for line in path.read_text().splitlines():
        if not line.strip():
            continue
        parts = line.split("\t")
        # cpp-lusearch prepends a query_file column; Java DumpTopDocs does not.
        # Both share the same trailing layout: <term> <rank> <path/empty> <score/empty>.
        if len(parts) >= 5:
            parts = parts[1:]
        if len(parts) < 4:
            continue
        term, rank_str, path_id, score_str = parts[0], parts[1], parts[2], parts[3]
        rank = int(rank_str)
        if rank == 0:
            results.setdefault(term, [])
            continue
        score = float(score_str) if score_str else 0.0
        results[term].append((rank, path_id, score))
    return results


# ── Pytest fixtures ────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def size():
    return os.environ.get("PHASE9_SIZE", "small")

@pytest.fixture(scope="module")
def corpus(size):
    files = _corpus_files(size)
    for f in files:
        if not f.exists():
            pytest.skip(f"DaCapo corpus file missing: {f}")
    return files

@pytest.fixture(scope="module")
def all_cells(tmp_path_factory, corpus):
    """Build both indexes, run all four searcher cells, return parsed TSVs."""
    _ensure_java_reference()
    _ensure_cpp_binaries()

    work = tmp_path_factory.mktemp("phase9")
    java_idx = work / "java_index"
    cpp_idx  = work / "cpp_index"
    _build_index_java(corpus, java_idx)
    _build_index_cpp (corpus, cpp_idx)

    cells = {}
    for writer_label, idx_dir in (("J", java_idx), ("cpp", cpp_idx)):
        for reader_label, runner in (("J", _search_java), ("cpp", _search_cpp)):
            tsv = work / f"{writer_label}_{reader_label}.tsv"
            runner(idx_dir, tsv)
            cells[(writer_label, reader_label)] = _parse_tsv(tsv)
    return cells


# ── Smoke ──────────────────────────────────────────────────────────────────────

def test_smoke_all_cells_produced(all_cells):
    for key, parsed in all_cells.items():
        assert parsed, f"cell {key} produced empty TSV"


def test_measure_tolerances(all_cells, capsys):
    """Diagnostic: print per-pair top-K overlap and score-delta distributions.

    Always passes; harvest the printed numbers to set the tolerance constants.
    Run with -s to see the output:
        pytest cpp-luindex/test_cpp_luindex_equivalence.py::test_measure_tolerances -s -q
    """
    pairs = [
        (("J","J"), ("J","cpp")),
        (("J","J"), ("cpp","J")),
        (("J","J"), ("cpp","cpp")),
        (("J","cpp"), ("cpp","cpp")),
        (("cpp","J"), ("cpp","cpp")),
    ]
    for a, b in pairs:
        ra = all_cells[a]
        rb = all_cells[b]
        common = set(ra) & set(rb)
        overlaps = []
        score_errs = []
        for term in common:
            paths_a = [r[1] for r in ra[term] if r[1]]
            paths_b = [r[1] for r in rb[term] if r[1]]
            if paths_a or paths_b:
                inter = set(paths_a) & set(paths_b)
                union = set(paths_a) | set(paths_b)
                overlaps.append(len(inter) / max(len(union), 1))
            sa = {r[1]: r[2] for r in ra[term] if r[1]}
            sb = {r[1]: r[2] for r in rb[term] if r[1]}
            for p in set(sa) & set(sb):
                if sa[p] == 0:
                    continue
                score_errs.append(abs(sa[p] - sb[p]) / abs(sa[p]))
        avg_o  = sum(overlaps)   / len(overlaps)   if overlaps   else float("nan")
        max_e  = max(score_errs)                   if score_errs else float("nan")
        avg_e  = sum(score_errs) / len(score_errs) if score_errs else float("nan")
        print(f"  {a} vs {b}:  avg_overlap={avg_o:.4f}  "
              f"avg_score_err={avg_e:.4e}  max_score_err={max_e:.4e}  "
              f"n_terms={len(common)}  n_pairs={len(score_errs)}")


# ── Pair-equivalence helper + six-pair EXIT GATE assertions ──────────────────

def _assert_pair_equivalent(
    pair_a: dict, pair_b: dict, label_a: str, label_b: str,
    overlap_min: float, score_err_max: float,
):
    common = set(pair_a) & set(pair_b)
    assert common, f"{label_a} and {label_b} share no query terms"

    overlaps = []
    score_errs = []
    for term in common:
        paths_a = [r[1] for r in pair_a[term] if r[1]]
        paths_b = [r[1] for r in pair_b[term] if r[1]]
        if paths_a or paths_b:
            inter = set(paths_a) & set(paths_b)
            union = set(paths_a) | set(paths_b)
            overlaps.append(len(inter) / max(len(union), 1))
        # Per §7.3: tie-break reorders permitted when scores agree within 1e-6.
        sa = {r[1]: r[2] for r in pair_a[term] if r[1]}
        sb = {r[1]: r[2] for r in pair_b[term] if r[1]}
        for p in set(sa) & set(sb):
            if sa[p] == 0:
                continue
            err = abs(sa[p] - sb[p]) / abs(sa[p])
            if abs(sa[p] - sb[p]) <= TIE_SCORE_EPSILON:
                continue
            score_errs.append(err)

    if overlaps:
        avg_overlap = sum(overlaps) / len(overlaps)
        assert avg_overlap >= overlap_min, (
            f"{label_a} vs {label_b}: avg path-overlap "
            f"{avg_overlap:.4f} < {overlap_min}"
        )
    if score_errs:
        max_err = max(score_errs)
        assert max_err <= score_err_max, (
            f"{label_a} vs {label_b}: max score-rel-err "
            f"{max_err:.4e} > {score_err_max:.4e}"
        )


def test_pair_jj_vs_jcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","J")], all_cells[("J","cpp")],
        "J/J", "J/cpp",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_jj_vs_cppj(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","J")], all_cells[("cpp","J")],
        "J/J", "cpp/J",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_jj_vs_cppcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","J")], all_cells[("cpp","cpp")],
        "J/J", "cpp/cpp",
        CROSS_TOP_K_OVERLAP_MIN, CROSS_SCORE_REL_ERROR_MAX,
    )

def test_pair_jcpp_vs_cppcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","cpp")], all_cells[("cpp","cpp")],
        "J/cpp", "cpp/cpp",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_cppj_vs_cppcpp(all_cells):
    _assert_pair_equivalent(
        all_cells[("cpp","J")], all_cells[("cpp","cpp")],
        "cpp/J", "cpp/cpp",
        SAME_PAIR_TOP_K_OVERLAP_MIN, SAME_PAIR_SCORE_REL_ERROR_MAX,
    )

def test_pair_jcpp_vs_cppj(all_cells):
    _assert_pair_equivalent(
        all_cells[("J","cpp")], all_cells[("cpp","J")],
        "J/cpp", "cpp/J",
        CROSS_TOP_K_OVERLAP_MIN, CROSS_SCORE_REL_ERROR_MAX,
    )
