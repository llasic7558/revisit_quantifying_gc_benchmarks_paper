# benchmarks/c-luindex/test_equivalence.py
"""Equivalence tests: C luindex vs Java Lucene term indexing."""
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
LUINDEX_BIN = BENCHMARK_DIR / os.environ.get("BINARY", "./luindex").lstrip("./")
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

# Thresholds. Updated 2026-04-22 after the Lucene 9.7.0 StandardAnalyzer
# transliteration (spec: 2026-04-22-c-luindex-lucene-transliteration-design.md).
# Previously 0.99 / 0.90 / 0.85 under the hand-ported ASCII tokenizer;
# the transliteration produces byte-identical term dumps vs Java Lucene.
TERM_OVERLAP_MIN = 1.0
DOC_COUNT_AGREEMENT_MIN = 1.0
TOTAL_FREQ_AGREEMENT_MIN = 1.0

# Legacy: old Lucene-classic stop-word set — kept for the informational
# explainers below. Lucene 9.x StandardAnalyzer no longer filters stop words,
# and our transliteration matches that behavior, so this is unused in asserts.
STOP_WORDS = {
    "a", "an", "and", "are", "as", "at", "be", "but", "by", "for",
    "if", "in", "into", "is", "it", "no", "not", "of", "on", "or",
    "such", "that", "the", "their", "then", "there", "these", "they",
    "this", "to", "was", "will", "with",
}


def _ensure_input():
    """Ensure linedoc input file exists."""
    if not INPUT_FILE.exists():
        pytest.skip(f"Input file not found: {INPUT_FILE}. Run DaCapo luindex once to extract.")


def _ensure_c_binary():
    """Ensure C luindex binary is built."""
    if not LUINDEX_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not LUINDEX_BIN.exists():
        pytest.skip("C luindex binary not found after make")


def _ensure_lucene_lib():
    """Ensure Lucene JARs are in lib/."""
    if not LUCENE_LIB.exists() or not list(LUCENE_LIB.glob("*.jar")):
        LUCENE_LIB.mkdir(parents=True, exist_ok=True)
        for jar in DACAPO_LUCENE_JARS.glob("lucene-core-*.jar"):
            (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())
        for jar in DACAPO_LUCENE_JARS.glob("lucene-backward-codecs-*.jar"):
            (LUCENE_LIB / jar.name).write_bytes(jar.read_bytes())


def _generate_golden():
    """Run Java LuceneTermDumper to produce golden/terms.tsv."""
    _ensure_input()
    _ensure_lucene_lib()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "LuceneTermDumper.java"
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    run_java(cp, "LuceneTermDumper", [str(INPUT_FILE), str(GOLDEN_DIR / "terms.tsv")])
    write_metadata(GOLDEN_DIR, {"input_sha256": sha256_file(INPUT_FILE)})


def _run_c_luindex(tmp_path):
    """Run C luindex and return paths to the generated artifacts."""
    _ensure_c_binary()
    _ensure_input()
    terms_path = tmp_path / "c_terms.tsv"
    index_dir = tmp_path / "index"
    index_dir.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        [str(LUINDEX_BIN), "--linedoc", str(INPUT_FILE),
         "--dump-terms", str(terms_path), "--output", str(index_dir)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C luindex failed:\n{result.stderr}")
    return terms_path, index_dir, result.stdout


import re as _re
_ASCII_ALPHA = _re.compile(r"^[a-zA-Z]+$")


def _load_alpha_terms(tsv_path):
    """Load TSV and filter to pure ASCII-alpha terms. Returns dict: term -> {doc_count, total_freq}."""
    rows = load_tsv(tsv_path)
    terms = {}
    for row in rows:
        term = row["term"]
        if _ASCII_ALPHA.match(term):
            terms[term.lower()] = {
                "doc_count": int(row["doc_count"]),
                "total_freq": int(row["total_freq"]),
            }
    return terms


# ── Fixtures ──────────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def golden_terms(regenerate):
    """Load or generate Java golden terms."""
    if regenerate:
        _generate_golden()
    golden_path = GOLDEN_DIR / "terms.tsv"
    if not golden_path.exists():
        pytest.skip("Golden files not found. Run with --regenerate")
    return _load_alpha_terms(golden_path)


@pytest.fixture(scope="module")
def c_terms(tmp_path_factory):
    """Run C luindex and return parsed alpha terms + stdout."""
    tmp = tmp_path_factory.mktemp("c_luindex")
    terms_path, index_dir, stdout = _run_c_luindex(tmp)
    return _load_alpha_terms(terms_path), stdout, terms_path, index_dir


@pytest.fixture(scope="module")
def c_terms_second(tmp_path_factory):
    """Second C luindex run for determinism checks."""
    tmp = tmp_path_factory.mktemp("c_luindex_second")
    terms_path, index_dir, stdout = _run_c_luindex(tmp)
    return _load_alpha_terms(terms_path), stdout, terms_path, index_dir


@pytest.fixture(scope="module")
def shared_terms(golden_terms, c_terms):
    """Compute overlap data used by multiple tests."""
    c, _, _, _ = c_terms
    java = golden_terms
    c_set = set(c.keys())
    java_set = set(java.keys())
    common = c_set & java_set
    return {
        "c": c,
        "java": java,
        "c_set": c_set,
        "java_set": java_set,
        "common": common,
    }


# ── Save outputs fixture ─────────────────────────────────────────────────────

@pytest.fixture(scope="module", autouse=True)
def save_artifacts(c_terms, golden_terms, shared_terms, save_outputs):
    """Save test outputs for visual inspection."""
    yield
    if not save_outputs:
        return
    c, _, c_path, _ = c_terms
    java = golden_terms
    data = shared_terms

    # Save C terms
    if c_path.exists():
        save_test_output(BENCHMARK_DIR, "c_terms.tsv", c_path.read_text())

    # Save diff TSV
    lines = ["term\tc_doc_count\tjava_doc_count\tc_freq\tjava_freq\tmatch"]
    for term in sorted(data["common"]):
        c_dc = c[term]["doc_count"]
        j_dc = java[term]["doc_count"]
        c_f = c[term]["total_freq"]
        j_f = java[term]["total_freq"]
        match = "yes" if c_dc == j_dc and c_f == j_f else "no"
        lines.append(f"{term}\t{c_dc}\t{j_dc}\t{c_f}\t{j_f}\t{match}")
    save_test_output(BENCHMARK_DIR, "diff_terms.tsv", "\n".join(lines))

    # Save comparison report
    overlap = len(data["common"]) / max(len(data["c_set"]), len(data["java_set"]), 1)
    dc_matches = sum(1 for t in data["common"] if c[t]["doc_count"] == java[t]["doc_count"])
    freq_matches = sum(1 for t in data["common"] if c[t]["total_freq"] == java[t]["total_freq"])
    n = max(len(data["common"]), 1)
    report = [
        "=== c-luindex Equivalence Report ===",
        f"C pure-alpha terms:    {len(data['c_set'])}",
        f"Java pure-alpha terms: {len(data['java_set'])}",
        f"Common terms:          {len(data['common'])}",
        f"Term overlap:          {overlap:.4f} ({overlap*100:.1f}%)",
        f"doc_count agreement:   {dc_matches}/{n} ({dc_matches/n*100:.1f}%)",
        f"total_freq agreement:  {freq_matches}/{n} ({freq_matches/n*100:.1f}%)",
        f"C-only terms:          {len(data['c_set'] - data['java_set'])}",
        f"Java-only terms:       {len(data['java_set'] - data['c_set'])}",
    ]
    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


# ── Tests ─────────────────────────────────────────────────────────────────────

def test_document_count(c_terms):
    """C indexes same number of documents as input file lines."""
    _, stdout, _, _ = c_terms
    # Parse "Documents:    500 (per iteration)" from summary output
    for line in stdout.split("\n"):
        if "Documents:" in line:
            count = int(line.split(":")[1].strip().split()[0])
            expected = sum(1 for _ in open(INPUT_FILE))
            assert count == expected, f"C doc count {count} != input lines {expected}"
            return
    pytest.fail("Could not parse document count from C luindex stdout")


def test_term_overlap(shared_terms):
    """Pure-alpha term vocabulary overlap >= 99%.

    Uses Java term count as denominator since Java is the reference.
    C has extra terms from ASCII-splitting accented words (e.g., café → caf).
    """
    data = shared_terms
    # What fraction of Java's terms does C also have?
    denom = len(data["java_set"])
    if denom == 0:
        pytest.skip("No Java terms")
    overlap = len(data["common"]) / denom
    assert overlap >= TERM_OVERLAP_MIN, (
        f"Term overlap {overlap:.4f} < {TERM_OVERLAP_MIN} "
        f"(common={len(data['common'])}, C={len(data['c_set'])}, Java={len(data['java_set'])})"
    )


def test_doc_count_agreement(shared_terms):
    """For shared terms, doc_count matches >= 90%."""
    data = shared_terms
    c, java = data["c"], data["java"]
    common = data["common"]
    if not common:
        pytest.skip("No common terms")
    matches = sum(1 for t in common if c[t]["doc_count"] == java[t]["doc_count"])
    agreement = matches / len(common)
    assert agreement >= DOC_COUNT_AGREEMENT_MIN, (
        f"doc_count agreement {agreement:.4f} < {DOC_COUNT_AGREEMENT_MIN} "
        f"({matches}/{len(common)})"
    )


def test_total_freq_agreement(shared_terms):
    """For shared terms, total_freq matches >= 85%."""
    data = shared_terms
    c, java = data["c"], data["java"]
    common = data["common"]
    if not common:
        pytest.skip("No common terms")
    matches = sum(1 for t in common if c[t]["total_freq"] == java[t]["total_freq"])
    agreement = matches / len(common)
    assert agreement >= TOTAL_FREQ_AGREEMENT_MIN, (
        f"total_freq agreement {agreement:.4f} < {TOTAL_FREQ_AGREEMENT_MIN} "
        f"({matches}/{len(common)})"
    )


def test_c_only_terms_explained(shared_terms):
    """C-only terms are from ASCII splitting of Unicode tokens (informational)."""
    data = shared_terms
    c_only = data["c_set"] - data["java_set"]
    short_terms = [t for t in c_only if len(t) <= 3]
    # Most C-only terms should be short fragments from splitting accented words
    print(f"\nC-only terms: {len(c_only)} total, {len(short_terms)} are <= 3 chars")
    if c_only:
        sample = sorted(c_only)[:20]
        print(f"  Sample: {sample}")


def test_java_only_terms_explained(shared_terms):
    """Java-only terms are stop words or single chars (informational)."""
    data = shared_terms
    java_only = data["java_set"] - data["c_set"]
    stop_word_terms = java_only & STOP_WORDS
    single_char = [t for t in java_only if len(t) == 1]
    print(f"\nJava-only terms: {len(java_only)} total")
    print(f"  Stop words: {len(stop_word_terms)} ({sorted(stop_word_terms)[:10]})")
    print(f"  Single char: {len(single_char)}")
    if java_only - stop_word_terms - set(single_char):
        remaining = sorted(java_only - stop_word_terms - set(single_char))[:20]
        print(f"  Other: {remaining}")


def test_deterministic_artifacts(c_terms, c_terms_second):
    """Repeated C runs produce identical term dumps and binary index artifacts."""
    _, _, terms_path1, index_dir1 = c_terms
    _, _, terms_path2, index_dir2 = c_terms_second
    assert terms_path1.read_text() == terms_path2.read_text(), "Term dumps differ across runs"
    assert (index_dir1 / "index.bin").read_bytes() == (index_dir2 / "index.bin").read_bytes(), \
        "index.bin differs across runs"
    assert (index_dir1 / "norms.bin").read_bytes() == (index_dir2 / "norms.bin").read_bytes(), \
        "norms.bin differs across runs"
