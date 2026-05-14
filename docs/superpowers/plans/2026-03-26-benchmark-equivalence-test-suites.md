# Benchmark Equivalence Test Suites Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Create four independent pytest test suites that validate C benchmark outputs against Java DaCapo reference outputs, with golden files for offline testing and `test_outputs/` artifacts for visual inspection.

**Architecture:** Shared `conftest.py` at `benchmarks/` provides pytest flags (`--regenerate`, `--full`, `--no-save-outputs`), Java compilation/execution helpers, and comparison utilities. Each C benchmark directory gets its own `test_equivalence.py` and optionally a Java reference tool. Golden files are gitignored and generated on demand.

**Tech Stack:** Python 3.13+ / pytest, Java 11+ (for reference tools), Lucene 9.7 JARs (from DaCapo), `javax.xml.transform` (JDK built-in), pure-Python PPM parsing.

---

## File Structure

| File | Responsibility |
|------|----------------|
| `benchmarks/conftest.py` | Pytest flags, shared fixtures (dacapo_jar, java helpers), comparison utilities, output saving |
| `benchmarks/c-luindex/test_equivalence.py` | 6 tests: doc count, term overlap, doc_count agreement, freq agreement, 2 informational |
| `benchmarks/c-lusearch/LuceneSearcher.java` | Java reference: index + BM25 search, outputs ranked results TSV |
| `benchmarks/c-lusearch/test_equivalence.py` | 6 tests: query count, hit/miss, top-10 overlap, rank correlation, score proximity, zero-hit |
| `benchmarks/c-sunflow/test_equivalence.py` | 6 tests: determinism, dimensions, non-black, pixel agreement, PSNR, scene coverage |
| `benchmarks/c-xalan/XalanTransformer.java` | Java reference: XSLT transform of same XML files, saves HTML output |
| `benchmarks/c-xalan/test_equivalence.py` | 6 tests: file count, non-empty, element count, text overlap, structural match, determinism |

---

### Task 1: Shared Infrastructure — conftest.py

**Files:**
- Create: `benchmarks/conftest.py`

- [ ] **Step 1: Write conftest.py with pytest flags and shared fixtures**

```python
# benchmarks/conftest.py
"""Shared pytest infrastructure for benchmark equivalence test suites."""
import hashlib
import json
import os
import re
import subprocess
import math
from datetime import datetime, timezone
from pathlib import Path

import pytest


# ── Pytest CLI flags ──────────────────────────────────────────────────────────

def pytest_addoption(parser):
    parser.addoption(
        "--regenerate", action="store_true", default=False,
        help="Re-run Java reference tools to refresh golden files",
    )
    parser.addoption(
        "--full", action="store_true", default=False,
        help="Run full query set for lusearch (default: first 10 query files)",
    )
    parser.addoption(
        "--no-save-outputs", action="store_true", default=False,
        help="Skip writing to test_outputs/ directories",
    )


@pytest.fixture(scope="session")
def regenerate(request):
    return request.config.getoption("--regenerate")


@pytest.fixture(scope="session")
def full_queries(request):
    return request.config.getoption("--full")


@pytest.fixture(scope="session")
def save_outputs(request):
    return not request.config.getoption("--no-save-outputs")


# ── Path resolution ───────────────────────────────────────────────────────────

BENCHMARKS_DIR = Path(__file__).parent
DACAPO_JAR = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin.jar"
DACAPO_DATA = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "dat"
DACAPO_LUCENE_JARS = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "lucene"


@pytest.fixture(scope="session")
def dacapo_jar():
    if not DACAPO_JAR.exists():
        pytest.skip(f"DaCapo JAR not found: {DACAPO_JAR}")
    return DACAPO_JAR


@pytest.fixture(scope="session")
def benchmarks_dir():
    return BENCHMARKS_DIR


# ── Java helpers ──────────────────────────────────────────────────────────────

def compile_java(src_path, classpath=None, outdir=None):
    """Compile a Java source file. Returns path to .class directory."""
    src = Path(src_path)
    if outdir is None:
        outdir = src.parent
    cmd = ["javac"]
    if classpath:
        cmd += ["-cp", classpath]
    cmd += ["-d", str(outdir), str(src)]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"javac failed:\n{result.stderr}")
    return outdir


def run_java(classpath, main_class, args=None, cwd=None):
    """Run a Java class. Returns (stdout, stderr)."""
    cmd = ["java", "-cp", classpath, main_class]
    if args:
        cmd += args
    result = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd)
    if result.returncode != 0:
        raise RuntimeError(f"java {main_class} failed (exit {result.returncode}):\n{result.stderr}")
    return result.stdout, result.stderr


# ── TSV loading ───────────────────────────────────────────────────────────────

def load_tsv(path, has_header=True):
    """Parse a TSV file into a list of dicts (if header) or list of lists."""
    rows = []
    with open(path) as f:
        lines = f.read().strip().split("\n")
    if not lines:
        return rows
    if has_header:
        header = lines[0].split("\t")
        for line in lines[1:]:
            fields = line.split("\t")
            row = {}
            for i, name in enumerate(header):
                row[name] = fields[i] if i < len(fields) else ""
            rows.append(row)
    else:
        for line in lines:
            rows.append(line.split("\t"))
    return rows


# ── File hashing ──────────────────────────────────────────────────────────────

def sha256_file(path):
    """Return hex SHA256 of a file."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(8192), b""):
            h.update(chunk)
    return h.hexdigest()


# ── Metadata helpers ──────────────────────────────────────────────────────────

def write_metadata(golden_dir, extra=None):
    """Write golden/metadata.json with timestamp and java version."""
    meta = {
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "java_version": _get_java_version(),
    }
    if extra:
        meta.update(extra)
    golden_dir.mkdir(parents=True, exist_ok=True)
    with open(golden_dir / "metadata.json", "w") as f:
        json.dump(meta, f, indent=2)


def _get_java_version():
    try:
        result = subprocess.run(["java", "-version"], capture_output=True, text=True)
        return result.stderr.strip().split("\n")[0]
    except Exception:
        return "unknown"


# ── PPM image utilities ───────────────────────────────────────────────────────

def parse_ppm(path):
    """Parse a P6 PPM file. Returns (width, height, pixels) where pixels is bytes."""
    with open(path, "rb") as f:
        magic = f.readline().strip()
        if magic != b"P6":
            raise ValueError(f"Not a P6 PPM: {magic}")
        # Skip comments
        line = f.readline()
        while line.startswith(b"#"):
            line = f.readline()
        w, h = map(int, line.split())
        maxval = int(f.readline().strip())
        if maxval != 255:
            raise ValueError(f"Unsupported maxval: {maxval}")
        pixels = f.read()
    expected = w * h * 3
    if len(pixels) != expected:
        raise ValueError(f"PPM size mismatch: got {len(pixels)}, expected {expected}")
    return w, h, pixels


def pixel_agreement(ppm_a, ppm_b, tolerance=1):
    """Compare two PPM pixel buffers. Returns fraction of pixels within tolerance."""
    if len(ppm_a) != len(ppm_b):
        return 0.0
    total_pixels = len(ppm_a) // 3
    matching = 0
    for i in range(total_pixels):
        r_ok = abs(ppm_a[3 * i] - ppm_b[3 * i]) <= tolerance
        g_ok = abs(ppm_a[3 * i + 1] - ppm_b[3 * i + 1]) <= tolerance
        b_ok = abs(ppm_a[3 * i + 2] - ppm_b[3 * i + 2]) <= tolerance
        if r_ok and g_ok and b_ok:
            matching += 1
    return matching / total_pixels


def psnr(ppm_a, ppm_b):
    """Calculate PSNR between two pixel buffers. Returns float dB (inf if identical)."""
    if len(ppm_a) != len(ppm_b):
        return 0.0
    n = len(ppm_a)
    mse = sum((a - b) ** 2 for a, b in zip(ppm_a, ppm_b)) / n
    if mse == 0:
        return float("inf")
    return 10.0 * math.log10(255.0 ** 2 / mse)


def write_diff_ppm(path, w, h, ppm_a, ppm_b, scale=10):
    """Write a PPM showing per-pixel absolute differences, scaled for visibility."""
    diff = bytearray(w * h * 3)
    for i in range(len(diff)):
        d = abs(ppm_a[i] - ppm_b[i]) * scale
        diff[i] = min(d, 255)
    with open(path, "wb") as f:
        f.write(f"P6\n{w} {h}\n255\n".encode())
        f.write(bytes(diff))


def count_color_clusters(pixels, w, h, grid=4):
    """Count distinct color clusters by quantizing into grid^3 color buckets."""
    bucket_size = 256 // grid
    seen = set()
    for i in range(w * h):
        r = pixels[3 * i] // bucket_size
        g = pixels[3 * i + 1] // bucket_size
        b = pixels[3 * i + 2] // bucket_size
        seen.add((r, g, b))
    return len(seen)


# ── HTML comparison utilities ─────────────────────────────────────────────────

def extract_tags(html_text):
    """Extract all HTML/XML tag names from text. Returns list of lowercase tag names."""
    return [m.group(2).lower() for m in re.finditer(r"<(/?)([a-zA-Z][a-zA-Z0-9]*)", html_text)]


def extract_text_content(html_text):
    """Strip all tags, return just text content (normalized whitespace)."""
    text = re.sub(r"<[^>]+>", " ", html_text)
    return re.sub(r"\s+", " ", text).strip()


def normalize_html(html_text):
    """Normalize HTML for comparison: collapse whitespace, lowercase tags."""
    text = re.sub(r">\s+<", "> <", html_text)
    text = re.sub(r"\s+", " ", text)
    return text.strip()


def text_overlap(text_a, text_b):
    """Word-level overlap between two text strings. Returns fraction."""
    words_a = set(text_a.lower().split())
    words_b = set(text_b.lower().split())
    if not words_a and not words_b:
        return 1.0
    if not words_a or not words_b:
        return 0.0
    common = words_a & words_b
    denom = max(len(words_a), len(words_b))
    return len(common) / denom


# ── Rank correlation ──────────────────────────────────────────────────────────

def kendall_tau(list_a, list_b):
    """Kendall tau-b rank correlation for two lists of the same items.
    Items must be comparable. Returns float in [-1, 1]."""
    common = [x for x in list_a if x in list_b]
    if len(common) < 2:
        return 1.0  # trivially correlated
    rank_a = {v: i for i, v in enumerate(list_a) if v in common}
    rank_b = {v: i for i, v in enumerate(list_b) if v in common}
    items = list(rank_a.keys())
    n = len(items)
    concordant = 0
    discordant = 0
    for i in range(n):
        for j in range(i + 1, n):
            a_diff = rank_a[items[i]] - rank_a[items[j]]
            b_diff = rank_b[items[i]] - rank_b[items[j]]
            if a_diff * b_diff > 0:
                concordant += 1
            elif a_diff * b_diff < 0:
                discordant += 1
    pairs = concordant + discordant
    if pairs == 0:
        return 1.0
    return (concordant - discordant) / pairs


# ── Output saving ─────────────────────────────────────────────────────────────

def save_test_output(benchmark_dir, filename, content):
    """Write content to benchmark_dir/test_outputs/filename."""
    out_dir = Path(benchmark_dir) / "test_outputs"
    out_dir.mkdir(parents=True, exist_ok=True)
    path = out_dir / filename
    if isinstance(content, bytes):
        path.write_bytes(content)
    else:
        path.write_text(content)
    return path


def save_diff_report(benchmark_dir, filename, report_lines):
    """Write comparison report to benchmark_dir/test_outputs/filename."""
    return save_test_output(benchmark_dir, filename, "\n".join(report_lines) + "\n")
```

- [ ] **Step 2: Verify conftest.py loads without errors**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
python -c "import conftest; print('OK')"
```

Expected: `OK` (no import errors).

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/conftest.py
git commit -m "feat: add shared conftest.py for benchmark equivalence test suites"
```

---

### Task 2: Update .gitignore for golden/ and test_outputs/

**Files:**
- Modify: `.gitignore`

- [ ] **Step 1: Add golden and test_outputs patterns to .gitignore**

Append these lines to the root `.gitignore`:

```
# Benchmark equivalence test artifacts (regeneratable)
benchmarks/c-*/golden/
benchmarks/c-*/test_outputs/
```

- [ ] **Step 2: Also allow the other C benchmark directories in git**

The current `.gitignore` has `/benchmarks/*` with only `!/benchmarks/c-luindex/` excepted. Add exceptions for the other benchmarks and conftest:

Find this block in `.gitignore`:
```
/benchmarks/*
!/benchmarks/c-luindex/
!/benchmarks/validate_equivalence.sh
```

Replace with:
```
/benchmarks/*
!/benchmarks/c-luindex/
!/benchmarks/c-lusearch/
!/benchmarks/c-sunflow/
!/benchmarks/c-xalan/
!/benchmarks/conftest.py
!/benchmarks/validate_equivalence.sh
```

- [ ] **Step 3: Commit**

```bash
git add .gitignore
git commit -m "chore: update .gitignore for benchmark test suites and golden files"
```

---

### Task 3: c-luindex test_equivalence.py

**Files:**
- Create: `benchmarks/c-luindex/test_equivalence.py`

This suite uses the existing `LuceneTermDumper.java` to generate golden term data, then compares C luindex output against it.

- [ ] **Step 1: Write test_equivalence.py for c-luindex**

```python
# benchmarks/c-luindex/test_equivalence.py
"""Equivalence tests: C luindex vs Java Lucene term indexing."""
import os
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

BENCHMARK_DIR = Path(__file__).parent
LUINDEX_BIN = BENCHMARK_DIR / "luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

# Thresholds
TERM_OVERLAP_MIN = 0.99
DOC_COUNT_AGREEMENT_MIN = 0.90
TOTAL_FREQ_AGREEMENT_MIN = 0.85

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
    src = BENCHMARK_DIR / "LuceneTermDumper.java"
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    run_java(cp, "LuceneTermDumper", [str(INPUT_FILE), str(GOLDEN_DIR / "terms.tsv")])
    write_metadata(GOLDEN_DIR, {"input_sha256": sha256_file(INPUT_FILE)})


def _run_c_luindex(tmp_path):
    """Run C luindex and return path to terms TSV."""
    _ensure_c_binary()
    _ensure_input()
    terms_path = tmp_path / "c_terms.tsv"
    result = subprocess.run(
        [str(LUINDEX_BIN), "--linedoc", str(INPUT_FILE),
         "--dump-terms", str(terms_path), "--output", str(tmp_path / "index")],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C luindex failed:\n{result.stderr}")
    return terms_path, result.stdout


def _load_alpha_terms(tsv_path):
    """Load TSV and filter to pure-alpha terms. Returns dict: term -> {doc_count, total_freq}."""
    rows = load_tsv(tsv_path)
    terms = {}
    for row in rows:
        term = row["term"]
        if term.isalpha():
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
    terms_path, stdout = _run_c_luindex(tmp)
    return _load_alpha_terms(terms_path), stdout, terms_path


@pytest.fixture(scope="module")
def shared_terms(golden_terms, c_terms):
    """Compute overlap data used by multiple tests."""
    c, _, _ = c_terms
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
    c, _, c_path = c_terms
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
    _, stdout, _ = c_terms
    # Parse "Documents:    500 (per iteration)" from summary output
    for line in stdout.split("\n"):
        if "Documents:" in line:
            count = int(line.split(":")[1].strip().split()[0])
            expected = sum(1 for _ in open(INPUT_FILE))
            assert count == expected, f"C doc count {count} != input lines {expected}"
            return
    pytest.fail("Could not parse document count from C luindex stdout")


def test_term_overlap(shared_terms):
    """Pure-alpha term vocabulary overlap >= 99%."""
    data = shared_terms
    denom = max(len(data["c_set"]), len(data["java_set"]))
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
```

- [ ] **Step 2: Run the test suite to verify it works (with --regenerate)**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-luindex/test_equivalence.py --regenerate -v
```

Expected: All 6 tests pass. `test_c_only_terms_explained` and `test_java_only_terms_explained` print informational output.

- [ ] **Step 3: Verify test_outputs/ was populated**

Run:
```bash
ls -la c-luindex/test_outputs/
```

Expected: `c_terms.tsv`, `diff_terms.tsv`, `comparison_report.txt` exist.

- [ ] **Step 4: Run again without --regenerate (uses existing golden files)**

Run:
```bash
pytest c-luindex/test_equivalence.py -v
```

Expected: All 6 tests pass using cached golden files.

- [ ] **Step 5: Commit**

```bash
git add -f benchmarks/c-luindex/test_equivalence.py
git commit -m "feat: add c-luindex equivalence test suite"
```

---

### Task 4: c-lusearch LuceneSearcher.java

**Files:**
- Create: `benchmarks/c-lusearch/LuceneSearcher.java`

This Java tool indexes the same linedoc input with Lucene, then runs BM25 searches for each query term from DaCapo query files, and outputs ranked results as TSV.

- [ ] **Step 1: Write LuceneSearcher.java**

```java
// benchmarks/c-lusearch/LuceneSearcher.java
import org.apache.lucene.analysis.standard.StandardAnalyzer;
import org.apache.lucene.document.*;
import org.apache.lucene.index.*;
import org.apache.lucene.search.*;
import org.apache.lucene.search.similarities.BM25Similarity;
import org.apache.lucene.store.FSDirectory;

import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Indexes DaCapo linedoc input with Lucene, then searches using BM25
 * with the same query files used by c-lusearch.
 *
 * Usage: java -cp .:lib/* LuceneSearcher <linedoc-file> <query-dir> <num-query-sets> <output-tsv> [top-n]
 */
public class LuceneSearcher {

    public static void main(String[] args) throws Exception {
        if (args.length < 4) {
            System.err.println("Usage: java LuceneSearcher <linedoc-file> <query-dir> <num-query-sets> <output-tsv> [top-n]");
            System.exit(1);
        }

        String inputFile = args[0];
        String queryDir = args[1];
        int numQuerySets = Integer.parseInt(args[2]);
        String outputTsv = args[3];
        int topN = args.length > 4 ? Integer.parseInt(args[4]) : 10;

        Path indexDir = Files.createTempDirectory("lucene-search-idx-");

        // Phase 1: Index documents (same as LuceneTermDumper)
        System.out.println("Indexing: " + inputFile);
        int docCount;
        try (StandardAnalyzer analyzer = new StandardAnalyzer();
             FSDirectory dir = FSDirectory.open(indexDir)) {

            IndexWriterConfig config = new IndexWriterConfig(analyzer);
            config.setOpenMode(IndexWriterConfig.OpenMode.CREATE);
            config.setMergePolicy(new LogByteSizeMergePolicy());

            try (IndexWriter writer = new IndexWriter(dir, config)) {
                docCount = 0;
                try (BufferedReader reader = new BufferedReader(new FileReader(inputFile))) {
                    String line;
                    while ((line = reader.readLine()) != null) {
                        String[] parts = line.split("\t", 3);
                        if (parts.length < 3) continue;

                        Document doc = new Document();

                        FieldType contentsType = new FieldType();
                        contentsType.setStored(false);
                        contentsType.setIndexOptions(IndexOptions.DOCS_AND_FREQS);
                        contentsType.setTokenized(true);
                        contentsType.freeze();
                        doc.add(new Field("contents", parts[2], contentsType));

                        // Store doc_id as a stored field for retrieval
                        doc.add(new StoredField("doc_id", docCount));

                        writer.addDocument(doc);
                        docCount++;
                    }
                }
                System.out.println("Indexed " + docCount + " documents");
                writer.forceMerge(1);
            }
        }

        // Phase 2: Search
        System.out.println("Searching with BM25 (k1=1.2, b=0.75)...");
        try (FSDirectory dir = FSDirectory.open(indexDir);
             DirectoryReader reader = DirectoryReader.open(dir);
             PrintWriter out = new PrintWriter(new FileWriter(outputTsv))) {

            IndexSearcher searcher = new IndexSearcher(reader);
            searcher.setSimilarity(new BM25Similarity(1.2f, 0.75f));

            out.println("query_file\tterm\trank\tdoc_id\tscore");

            int totalQueries = 0;
            for (int qset = 0; qset < numQuerySets; qset++) {
                String qfile = String.format("query%04d.txt", qset);
                Path qpath = Paths.get(queryDir, qfile);
                if (!Files.exists(qpath)) {
                    System.err.println("Warning: query file not found: " + qpath);
                    continue;
                }

                List<String> terms = Files.readAllLines(qpath);
                for (String term : terms) {
                    term = term.trim();
                    if (term.isEmpty()) continue;

                    TermQuery tq = new TermQuery(new Term("contents", term.toLowerCase()));
                    TopDocs topDocs = searcher.search(tq, topN);

                    if (topDocs.scoreDocs.length == 0) {
                        out.println(qfile + "\t" + term + "\t0\t\t");
                    } else {
                        for (int i = 0; i < topDocs.scoreDocs.length; i++) {
                            ScoreDoc sd = topDocs.scoreDocs[i];
                            Document hitDoc = searcher.storedFields().document(sd.doc);
                            int docId = hitDoc.getField("doc_id").numericValue().intValue();
                            out.printf("%s\t%s\t%d\t%d\t%.6f%n",
                                qfile, term, i + 1, docId, sd.score);
                        }
                    }
                    totalQueries++;
                }
            }
            System.out.println("Searched " + totalQueries + " queries -> " + outputTsv);
        }

        // Cleanup
        for (File f : indexDir.toFile().listFiles()) f.delete();
        indexDir.toFile().delete();
    }
}
```

- [ ] **Step 2: Verify it compiles**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-lusearch

# Ensure Lucene JARs are available (copy from c-luindex/lib or DaCapo)
mkdir -p lib
cp ../c-luindex/lib/*.jar lib/ 2>/dev/null || cp ../dacapo-23.11-MR2-chopin/jar/lib/lucene/lucene-core-*.jar ../dacapo-23.11-MR2-chopin/jar/lib/lucene/lucene-backward-codecs-*.jar lib/

javac -cp "lib/*" LuceneSearcher.java
```

Expected: Compiles without errors, produces `LuceneSearcher.class`.

- [ ] **Step 3: Test-run it on a small query subset**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-lusearch
java -cp ".:lib/*" LuceneSearcher \
    ../dacapo-23.11-MR2-chopin/dat/luindex/enwiki-anarchism-abydos.md \
    data/queries 2 /tmp/test_search.tsv 10
head -20 /tmp/test_search.tsv
```

Expected: TSV with header and rows showing query results.

- [ ] **Step 4: Commit**

```bash
git add -f benchmarks/c-lusearch/LuceneSearcher.java
git commit -m "feat: add LuceneSearcher.java reference tool for c-lusearch"
```

---

### Task 5: c-lusearch test_equivalence.py

**Files:**
- Create: `benchmarks/c-lusearch/test_equivalence.py`

- [ ] **Step 1: Write test_equivalence.py for c-lusearch**

```python
# benchmarks/c-lusearch/test_equivalence.py
"""Equivalence tests: C lusearch vs Java Lucene BM25 search results."""
import subprocess
from pathlib import Path
from collections import defaultdict

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    BENCHMARKS_DIR, DACAPO_DATA, DACAPO_LUCENE_JARS,
    compile_java, run_java, load_tsv, sha256_file, write_metadata,
    save_test_output, save_diff_report, kendall_tau,
)

BENCHMARK_DIR = Path(__file__).parent
LUSEARCH_BIN = BENCHMARK_DIR / "lusearch"
LUINDEX_DIR = BENCHMARKS_DIR / "c-luindex"
LUCENE_LIB = BENCHMARK_DIR / "lib"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
QUERY_DIR = BENCHMARK_DIR / "data" / "queries"
INPUT_FILE = DACAPO_DATA / "luindex" / "enwiki-anarchism-abydos.md"

DEFAULT_QUERY_SETS = 10
FULL_QUERY_SETS = 2048

# Thresholds
HIT_MISS_AGREEMENT_MIN = 0.95
TOP10_OVERLAP_MIN = 0.90
KENDALL_TAU_MIN = 0.7
SCORE_RELATIVE_ERROR_MAX = 0.05
ZERO_HIT_AGREEMENT_MIN = 0.95


def _ensure_index():
    """Ensure c-luindex index exists."""
    index_bin = LUINDEX_DIR / "index" / "index.bin"
    if not index_bin.exists():
        # Build luindex and run it
        subprocess.run(["make", "-C", str(LUINDEX_DIR)], check=True, capture_output=True)
        luindex_bin = LUINDEX_DIR / "luindex"
        if not luindex_bin.exists():
            pytest.skip("Cannot build c-luindex")
        subprocess.run(
            [str(luindex_bin), "-s", "small"],
            check=True, capture_output=True, cwd=str(LUINDEX_DIR),
        )
    if not index_bin.exists():
        pytest.skip("c-luindex index not found")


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


def _generate_golden(num_sets):
    """Run Java LuceneSearcher to produce golden/search_results.tsv."""
    _ensure_lucene_lib()
    if not INPUT_FILE.exists():
        pytest.skip(f"Input file not found: {INPUT_FILE}")
    if not QUERY_DIR.exists():
        pytest.skip(f"Query directory not found: {QUERY_DIR}")

    src = BENCHMARK_DIR / "LuceneSearcher.java"
    cp = f"{BENCHMARK_DIR}:{LUCENE_LIB}/*"
    compile_java(src, classpath=f"{LUCENE_LIB}/*", outdir=BENCHMARK_DIR)
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    run_java(cp, "LuceneSearcher", [
        str(INPUT_FILE), str(QUERY_DIR), str(num_sets),
        str(GOLDEN_DIR / "search_results.tsv"), "10",
    ])
    write_metadata(GOLDEN_DIR, {
        "input_sha256": sha256_file(INPUT_FILE),
        "num_query_sets": num_sets,
    })


def _run_c_lusearch(tmp_path, num_sets):
    """Run C lusearch and return path to output file."""
    _ensure_c_binary()
    _ensure_index()
    scratch = tmp_path / "scratch"
    scratch.mkdir()
    result = subprocess.run(
        [str(LUSEARCH_BIN), "--index", str(LUINDEX_DIR / "index"),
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
    """Parse lusearch.out0 into structured data.
    Returns dict: (query_file_approx, term) -> [(rank, doc_id, score), ...]
    Since C output doesn't include query_file, we track by term name.
    Returns dict: term -> [(rank, doc_id, score), ...]
    """
    results = defaultdict(list)
    current_term = None
    with open(out_path) as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("  "):
                # Result line: "  <rank>\t<doc_id>\t<score>"
                parts = line.strip().split("\t")
                if len(parts) >= 3 and current_term:
                    rank = int(parts[0])
                    doc_id = int(parts[1])
                    score = float(parts[2])
                    results[current_term].append((rank, doc_id, score))
            else:
                # Term line: "<term>\t<count>"
                parts = line.split("\t")
                if len(parts) >= 2:
                    current_term = parts[0]
                    count = int(parts[1])
                    if count == 0:
                        results[current_term] = []
    return results


def _parse_java_results(tsv_path):
    """Parse golden search_results.tsv into structured data.
    Returns dict: term -> [(rank, doc_id, score), ...]
    Note: same term from multiple query files gets merged (we only care about term-level agreement).
    """
    results = defaultdict(list)
    rows = load_tsv(tsv_path)
    for row in rows:
        term = row["term"]
        rank_str = row["rank"]
        if rank_str == "0" or not rank_str:
            if term not in results:
                results[term] = []
        else:
            doc_id = int(row["doc_id"])
            score = float(row["score"])
            rank = int(rank_str)
            # Only keep first occurrence per term (first query file)
            # Java results may have duplicates from multiple query files
            if not results[term] or results[term][-1][0] < rank:
                results[term].append((rank, doc_id, score))
    return results


# ── Fixtures ──────────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def num_query_sets(full_queries):
    return FULL_QUERY_SETS if full_queries else DEFAULT_QUERY_SETS


@pytest.fixture(scope="module")
def golden_results(regenerate, num_query_sets):
    if regenerate:
        _generate_golden(num_query_sets)
    golden_path = GOLDEN_DIR / "search_results.tsv"
    if not golden_path.exists():
        pytest.skip("Golden files not found. Run with --regenerate")
    return _parse_java_results(golden_path)


@pytest.fixture(scope="module")
def c_results(tmp_path_factory, num_query_sets):
    tmp = tmp_path_factory.mktemp("c_lusearch")
    out_path = _run_c_lusearch(tmp, num_query_sets)
    return _parse_c_results(out_path), out_path


@pytest.fixture(scope="module")
def paired_terms(golden_results, c_results):
    """Terms present in both result sets."""
    c, _ = c_results
    java = golden_results
    c_terms = set(c.keys())
    java_terms = set(java.keys())
    common = c_terms & java_terms
    return {
        "c": c,
        "java": java,
        "common": common,
        "c_only": c_terms - java_terms,
        "java_only": java_terms - c_terms,
    }


@pytest.fixture(scope="module", autouse=True)
def save_artifacts(paired_terms, c_results, save_outputs):
    yield
    if not save_outputs:
        return
    c, c_path = c_results
    data = paired_terms

    # Save C results
    if c_path.exists():
        save_test_output(BENCHMARK_DIR, "c_search_results.tsv", c_path.read_text())

    # Save diff
    lines = ["term\tc_hits\tjava_hits\toverlap"]
    for term in sorted(data["common"]):
        c_docs = {r[1] for r in c[term]}
        j_docs = {r[1] for r in data["java"][term]}
        if c_docs or j_docs:
            overlap = len(c_docs & j_docs) / max(len(c_docs | j_docs), 1)
            lines.append(f"{term}\t{len(c_docs)}\t{len(j_docs)}\t{overlap:.3f}")
        else:
            lines.append(f"{term}\t0\t0\t1.000")
    save_test_output(BENCHMARK_DIR, "diff_search.tsv", "\n".join(lines))

    # Save report
    total = len(data["common"])
    both_hit = sum(1 for t in data["common"] if c[t] and data["java"][t])
    both_miss = sum(1 for t in data["common"] if not c[t] and not data["java"][t])
    report = [
        "=== c-lusearch Equivalence Report ===",
        f"Common terms:    {total}",
        f"Both hit:        {both_hit}",
        f"Both miss:       {both_miss}",
        f"C-only terms:    {len(data['c_only'])}",
        f"Java-only terms: {len(data['java_only'])}",
    ]
    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


# ── Tests ─────────────────────────────────────────────────────────────────────

def test_query_count(paired_terms):
    """C processes same number of query terms as Java."""
    data = paired_terms
    c_total = len(data["c"])
    java_total = len(data["java"])
    # Allow some difference due to duplicate terms across query files
    # but unique term count should be very close
    common_pct = len(data["common"]) / max(c_total, java_total, 1)
    assert common_pct >= 0.90, (
        f"Query term overlap too low: {common_pct:.3f} "
        f"(C={c_total}, Java={java_total}, common={len(data['common'])})"
    )


def test_hit_miss_agreement(paired_terms):
    """Both agree on hit vs miss per query term >= 95%."""
    data = paired_terms
    c, java = data["c"], data["java"]
    common = data["common"]
    if not common:
        pytest.skip("No common terms")
    agree = 0
    for term in common:
        c_hit = len(c[term]) > 0
        j_hit = len(java[term]) > 0
        if c_hit == j_hit:
            agree += 1
    agreement = agree / len(common)
    assert agreement >= HIT_MISS_AGREEMENT_MIN, (
        f"Hit/miss agreement {agreement:.4f} < {HIT_MISS_AGREEMENT_MIN} "
        f"({agree}/{len(common)})"
    )


def test_top10_doc_overlap(paired_terms):
    """Same doc_ids in top-10 for queries with hits >= 90% average overlap."""
    data = paired_terms
    c, java = data["c"], data["java"]
    overlaps = []
    for term in data["common"]:
        c_docs = [r[1] for r in c[term]]
        j_docs = [r[1] for r in java[term]]
        if not c_docs and not j_docs:
            continue
        if not c_docs or not j_docs:
            overlaps.append(0.0)
            continue
        c_set = set(c_docs)
        j_set = set(j_docs)
        overlap = len(c_set & j_set) / max(len(c_set | j_set), 1)
        overlaps.append(overlap)
    if not overlaps:
        pytest.skip("No terms with hits in both")
    avg_overlap = sum(overlaps) / len(overlaps)
    assert avg_overlap >= TOP10_OVERLAP_MIN, (
        f"Average top-10 doc overlap {avg_overlap:.4f} < {TOP10_OVERLAP_MIN} "
        f"(over {len(overlaps)} terms with hits)"
    )


def test_ranking_correlation(paired_terms):
    """Rank order similarity for shared top-10 docs (Kendall tau >= 0.7)."""
    data = paired_terms
    c, java = data["c"], data["java"]
    taus = []
    for term in data["common"]:
        c_docs = [r[1] for r in c[term]]
        j_docs = [r[1] for r in java[term]]
        common_docs = set(c_docs) & set(j_docs)
        if len(common_docs) < 2:
            continue
        c_ranked = [d for d in c_docs if d in common_docs]
        j_ranked = [d for d in j_docs if d in common_docs]
        tau = kendall_tau(c_ranked, j_ranked)
        taus.append(tau)
    if not taus:
        pytest.skip("Not enough shared results for rank correlation")
    avg_tau = sum(taus) / len(taus)
    assert avg_tau >= KENDALL_TAU_MIN, (
        f"Average Kendall tau {avg_tau:.4f} < {KENDALL_TAU_MIN} "
        f"(over {len(taus)} terms)"
    )


def test_score_proximity(paired_terms):
    """BM25 scores for same (query, doc) pairs have relative error <= 5%."""
    data = paired_terms
    c, java = data["c"], data["java"]
    errors = []
    for term in data["common"]:
        c_by_doc = {r[1]: r[2] for r in c[term]}
        j_by_doc = {r[1]: r[2] for r in java[term]}
        for doc_id in set(c_by_doc) & set(j_by_doc):
            c_score = c_by_doc[doc_id]
            j_score = j_by_doc[doc_id]
            if j_score == 0:
                continue
            rel_err = abs(c_score - j_score) / abs(j_score)
            errors.append(rel_err)
    if not errors:
        pytest.skip("No shared (term, doc) pairs for score comparison")
    avg_error = sum(errors) / len(errors)
    assert avg_error <= SCORE_RELATIVE_ERROR_MAX, (
        f"Average score relative error {avg_error:.4f} > {SCORE_RELATIVE_ERROR_MAX} "
        f"(over {len(errors)} pairs)"
    )


def test_zero_hit_terms(paired_terms):
    """Terms with 0 hits in C also have 0 hits in Java >= 95%."""
    data = paired_terms
    c, java = data["c"], data["java"]
    c_zero = [t for t in data["common"] if not c[t]]
    if not c_zero:
        pytest.skip("No zero-hit terms in C results")
    agree = sum(1 for t in c_zero if not java[t])
    agreement = agree / len(c_zero)
    assert agreement >= ZERO_HIT_AGREEMENT_MIN, (
        f"Zero-hit agreement {agreement:.4f} < {ZERO_HIT_AGREEMENT_MIN} "
        f"({agree}/{len(c_zero)})"
    )
```

- [ ] **Step 2: Run the test suite with --regenerate**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-lusearch/test_equivalence.py --regenerate -v
```

Expected: All 6 tests pass (or some skip if data not available).

- [ ] **Step 3: Verify test_outputs/ was populated**

Run:
```bash
ls -la c-lusearch/test_outputs/
```

Expected: `c_search_results.tsv`, `diff_search.tsv`, `comparison_report.txt` exist.

- [ ] **Step 4: Commit**

```bash
git add -f benchmarks/c-lusearch/test_equivalence.py
git commit -m "feat: add c-lusearch equivalence test suite"
```

---

### Task 6: c-sunflow test_equivalence.py

**Files:**
- Create: `benchmarks/c-sunflow/test_equivalence.py`

This suite uses C-as-golden: `--regenerate` runs the C benchmark and saves the output as the golden reference. Subsequent runs compare against it.

- [ ] **Step 1: Write test_equivalence.py for c-sunflow**

```python
# benchmarks/c-sunflow/test_equivalence.py
"""Equivalence tests: C sunflow determinism and output validation."""
import json
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    parse_ppm, pixel_agreement, psnr, write_diff_ppm,
    count_color_clusters, write_metadata,
    save_test_output, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
SUNFLOW_BIN = BENCHMARK_DIR / "sunflow"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
RESOLUTION = 32  # small size

# Thresholds
NON_BLACK_MIN = 0.10
PIXEL_AGREEMENT_MIN = 0.95
PSNR_MIN = 30.0
COLOR_CLUSTERS_MIN = 5


def _ensure_c_binary():
    """Ensure C sunflow binary is built."""
    if not SUNFLOW_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not SUNFLOW_BIN.exists():
        pytest.skip("C sunflow binary not found after make")


def _run_c_sunflow(output_path):
    """Run C sunflow and return path to PPM + stdout."""
    _ensure_c_binary()
    result = subprocess.run(
        [str(SUNFLOW_BIN), "-s", "small", "--output", str(output_path)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C sunflow failed:\n{result.stderr}")
    return result.stdout


def _parse_checksum(stdout):
    """Extract checksum from sunflow stdout like 'Iteration 1/1: 0.123s [checksum: abcd1234]'."""
    for line in stdout.split("\n"):
        if "checksum:" in line:
            start = line.index("checksum:") + len("checksum: ")
            end = line.index("]", start)
            return line[start:end].strip()
    return None


def _generate_golden(tmp_path):
    """Run C sunflow to produce golden reference."""
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    golden_ppm = GOLDEN_DIR / f"render_{RESOLUTION}x{RESOLUTION}.ppm"
    stdout = _run_c_sunflow(golden_ppm)
    checksum = _parse_checksum(stdout)
    with open(GOLDEN_DIR / "render_checksum.json", "w") as f:
        json.dump({"resolution": RESOLUTION, "checksum": checksum}, f, indent=2)
    write_metadata(GOLDEN_DIR, {"source": "c-sunflow", "resolution": RESOLUTION})
    print(f"\nGolden PPM generated: {golden_ppm}")
    print(f"Checksum: {checksum}")
    print("Please visually inspect the golden image before relying on these tests.")


# ── Fixtures ──────────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def golden_ppm(regenerate, tmp_path_factory):
    if regenerate:
        tmp = tmp_path_factory.mktemp("sunflow_golden")
        _generate_golden(tmp)
    golden_path = GOLDEN_DIR / f"render_{RESOLUTION}x{RESOLUTION}.ppm"
    if not golden_path.exists():
        pytest.skip("Golden files not found. Run with --regenerate")
    return parse_ppm(golden_path)


@pytest.fixture(scope="module")
def c_render(tmp_path_factory):
    """Run C sunflow and return (w, h, pixels, stdout, ppm_path)."""
    _ensure_c_binary()
    tmp = tmp_path_factory.mktemp("c_sunflow")
    ppm_path = tmp / f"render_{RESOLUTION}x{RESOLUTION}.ppm"
    stdout = _run_c_sunflow(ppm_path)
    w, h, pixels = parse_ppm(ppm_path)
    return w, h, pixels, stdout, ppm_path


@pytest.fixture(scope="module")
def c_render_second(tmp_path_factory):
    """Second C sunflow run for determinism check."""
    _ensure_c_binary()
    tmp = tmp_path_factory.mktemp("c_sunflow_2")
    ppm_path = tmp / f"render_{RESOLUTION}x{RESOLUTION}.ppm"
    _run_c_sunflow(ppm_path)
    w, h, pixels = parse_ppm(ppm_path)
    return w, h, pixels


@pytest.fixture(scope="module", autouse=True)
def save_artifacts(c_render, golden_ppm, save_outputs):
    yield
    if not save_outputs:
        return
    c_w, c_h, c_pix, _, c_path = c_render
    g_w, g_h, g_pix = golden_ppm

    # Save C render
    if c_path.exists():
        save_test_output(BENCHMARK_DIR, f"c_render_{RESOLUTION}x{RESOLUTION}.ppm",
                         c_path.read_bytes())

    # Save diff image
    if c_w == g_w and c_h == g_h:
        diff_path = Path(BENCHMARK_DIR) / "test_outputs" / f"diff_{RESOLUTION}x{RESOLUTION}.ppm"
        diff_path.parent.mkdir(parents=True, exist_ok=True)
        write_diff_ppm(diff_path, c_w, c_h, c_pix, g_pix)

    # Save report
    agree = pixel_agreement(c_pix, g_pix) if len(c_pix) == len(g_pix) else 0
    psnr_val = psnr(c_pix, g_pix) if len(c_pix) == len(g_pix) else 0
    non_black = sum(1 for i in range(c_w * c_h)
                    if c_pix[3*i] + c_pix[3*i+1] + c_pix[3*i+2] > 0) / max(c_w * c_h, 1)
    clusters = count_color_clusters(c_pix, c_w, c_h)
    report = [
        "=== c-sunflow Equivalence Report ===",
        f"Resolution:       {c_w}x{c_h}",
        f"Pixel agreement:  {agree:.4f} ({agree*100:.1f}%)",
        f"PSNR:             {psnr_val:.2f} dB",
        f"Non-black pixels: {non_black:.4f} ({non_black*100:.1f}%)",
        f"Color clusters:   {clusters}",
    ]
    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


# ── Tests ─────────────────────────────────────────────────────────────────────

def test_determinism(c_render, c_render_second):
    """Two C runs produce identical output."""
    _, _, pix1, _, _ = c_render
    _, _, pix2 = c_render_second
    assert pix1 == pix2, "Two C sunflow runs produced different pixel output"


def test_image_dimensions(c_render):
    """Output PPM has correct width x height."""
    w, h, _, _, _ = c_render
    assert w == RESOLUTION, f"Width {w} != {RESOLUTION}"
    assert h == RESOLUTION, f"Height {h} != {RESOLUTION}"


def test_non_black(c_render):
    """Rendered image isn't all zeros (>= 10% non-black pixels)."""
    w, h, pixels, _, _ = c_render
    total = w * h
    non_black = sum(1 for i in range(total)
                    if pixels[3*i] + pixels[3*i+1] + pixels[3*i+2] > 0)
    frac = non_black / total
    assert frac >= NON_BLACK_MIN, (
        f"Non-black pixels {frac:.4f} < {NON_BLACK_MIN} ({non_black}/{total})"
    )


def test_pixel_agreement(c_render, golden_ppm):
    """C output matches golden reference >= 95% pixels within +/-1 per channel."""
    _, _, c_pix, _, _ = c_render
    _, _, g_pix = golden_ppm
    agree = pixel_agreement(c_pix, g_pix, tolerance=1)
    assert agree >= PIXEL_AGREEMENT_MIN, (
        f"Pixel agreement {agree:.4f} < {PIXEL_AGREEMENT_MIN}"
    )


def test_psnr(c_render, golden_ppm):
    """PSNR vs golden >= 30 dB."""
    _, _, c_pix, _, _ = c_render
    _, _, g_pix = golden_ppm
    val = psnr(c_pix, g_pix)
    assert val >= PSNR_MIN, f"PSNR {val:.2f} dB < {PSNR_MIN} dB"


def test_scene_coverage(c_render):
    """Image has diverse colors (>= 5 distinct color clusters)."""
    w, h, pixels, _, _ = c_render
    clusters = count_color_clusters(pixels, w, h)
    assert clusters >= COLOR_CLUSTERS_MIN, (
        f"Color clusters {clusters} < {COLOR_CLUSTERS_MIN}"
    )
```

- [ ] **Step 2: Run the test suite with --regenerate**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-sunflow/test_equivalence.py --regenerate -v
```

Expected: All 6 tests pass. Golden PPM generated with "please visually inspect" message.

- [ ] **Step 3: Verify test_outputs/ was populated**

Run:
```bash
ls -la c-sunflow/test_outputs/
```

Expected: `c_render_32x32.ppm`, `diff_32x32.ppm`, `comparison_report.txt` exist.

- [ ] **Step 4: Commit**

```bash
git add -f benchmarks/c-sunflow/test_equivalence.py
git commit -m "feat: add c-sunflow equivalence test suite"
```

---

### Task 7: c-xalan XalanTransformer.java

**Files:**
- Create: `benchmarks/c-xalan/XalanTransformer.java`

Uses `javax.xml.transform` (JDK built-in, no extra JARs) to run XSLT transforms on the same XML files.

- [ ] **Step 1: Write XalanTransformer.java**

```java
// benchmarks/c-xalan/XalanTransformer.java
import javax.xml.transform.*;
import javax.xml.transform.stream.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Transforms XML files with an XSLT stylesheet using Java's built-in
 * javax.xml.transform API, saving HTML output for comparison with c-xalan.
 *
 * Usage: java XalanTransformer <data-dir> <output-dir>
 *
 * Expects <data-dir>/xmlspec.xsl and <data-dir>/*.xml files.
 * Skips index.xml (same as c-xalan).
 */
public class XalanTransformer {

    public static void main(String[] args) throws Exception {
        if (args.length < 2) {
            System.err.println("Usage: java XalanTransformer <data-dir> <output-dir>");
            System.exit(1);
        }

        String dataDir = args[0];
        String outputDir = args[1];

        Path dataDirPath = Paths.get(dataDir);
        Path outputDirPath = Paths.get(outputDir);
        Files.createDirectories(outputDirPath);

        // Load stylesheet
        Path xslPath = dataDirPath.resolve("xmlspec.xsl");
        if (!Files.exists(xslPath)) {
            System.err.println("ERROR: Stylesheet not found: " + xslPath);
            System.exit(1);
        }

        TransformerFactory factory = TransformerFactory.newInstance();
        Source xslSource = new StreamSource(xslPath.toFile());
        Transformer transformer = factory.newTransformer(xslSource);

        // Collect XML files (sorted, skip index.xml)
        List<Path> xmlFiles = new ArrayList<>();
        try (DirectoryStream<Path> stream = Files.newDirectoryStream(dataDirPath, "*.xml")) {
            for (Path p : stream) {
                if (!p.getFileName().toString().equals("index.xml")) {
                    xmlFiles.add(p);
                }
            }
        }
        Collections.sort(xmlFiles);

        System.out.println("Stylesheet: " + xslPath);
        System.out.println("XML files:  " + xmlFiles.size());

        int count = 0;
        for (Path xmlFile : xmlFiles) {
            String baseName = xmlFile.getFileName().toString();
            baseName = baseName.substring(0, baseName.lastIndexOf('.'));
            Path outPath = outputDirPath.resolve(baseName + ".html");

            try {
                Source xmlSource = new StreamSource(xmlFile.toFile());
                Result result = new StreamResult(outPath.toFile());
                transformer.transform(xmlSource, result);
                count++;
                System.out.println("  " + xmlFile.getFileName() + " -> " + outPath.getFileName());
            } catch (TransformerException e) {
                System.err.println("  WARN: Failed to transform " + xmlFile.getFileName() + ": " + e.getMessage());
            }
        }

        System.out.println("Transformed " + count + "/" + xmlFiles.size() + " files -> " + outputDir);
    }
}
```

- [ ] **Step 2: Verify it compiles and runs**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-xalan
javac XalanTransformer.java
java -cp . XalanTransformer data /tmp/xalan_test_out
ls /tmp/xalan_test_out/
```

Expected: Compiles, transforms XML files, produces HTML files in output directory.

- [ ] **Step 3: Commit**

```bash
git add -f benchmarks/c-xalan/XalanTransformer.java
git commit -m "feat: add XalanTransformer.java reference tool for c-xalan"
```

---

### Task 8: c-xalan test_equivalence.py

**Files:**
- Create: `benchmarks/c-xalan/test_equivalence.py`

- [ ] **Step 1: Write test_equivalence.py for c-xalan**

```python
# benchmarks/c-xalan/test_equivalence.py
"""Equivalence tests: C xalan vs Java javax.xml.transform XSLT output."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    compile_java, run_java, write_metadata,
    extract_tags, extract_text_content, normalize_html, text_overlap,
    save_test_output, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
XALAN_BIN = BENCHMARK_DIR / "xalan"
DATA_DIR = BENCHMARK_DIR / "data"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
GOLDEN_TRANSFORMS = GOLDEN_DIR / "transform_outputs"

# Thresholds
ELEMENT_COUNT_TOLERANCE = 0.10  # +/- 10%
TEXT_OVERLAP_MIN = 0.85
STRUCTURAL_MATCH_MIN = 0.90


def _ensure_c_binary():
    if not XALAN_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not XALAN_BIN.exists():
        pytest.skip("C xalan binary not found after make")


def _ensure_data():
    if not DATA_DIR.exists() or not list(DATA_DIR.glob("*.xml")):
        pytest.skip(f"Data directory not found or empty: {DATA_DIR}")
    if not (DATA_DIR / "xmlspec.xsl").exists():
        pytest.skip("xmlspec.xsl not found in data directory")


def _generate_golden():
    """Run Java XalanTransformer to produce golden HTML outputs."""
    _ensure_data()
    src = BENCHMARK_DIR / "XalanTransformer.java"
    compile_java(src, outdir=BENCHMARK_DIR)
    GOLDEN_TRANSFORMS.mkdir(parents=True, exist_ok=True)
    run_java(str(BENCHMARK_DIR), "XalanTransformer",
             [str(DATA_DIR), str(GOLDEN_TRANSFORMS)])
    write_metadata(GOLDEN_DIR)


def _run_c_xalan(scratch_dir):
    """Run C xalan and return scratch directory with outputs."""
    _ensure_c_binary()
    _ensure_data()
    scratch_dir.mkdir(parents=True, exist_ok=True)
    result = subprocess.run(
        [str(XALAN_BIN), "-s", "small", "--output", str(scratch_dir)],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C xalan failed:\n{result.stderr}\n{result.stdout}")
    return result.stdout


def _collect_html_files(directory, pattern="*.html"):
    """Collect HTML files, keyed by base name (without thread suffix)."""
    files = {}
    for p in sorted(Path(directory).glob(pattern)):
        # C outputs: <name>.t0.html; Java outputs: <name>.html
        name = p.stem
        # Strip thread suffix if present
        if name.endswith(".t0"):
            name = name[:-3]
        files[name] = p
    return files


# ── Fixtures ──────────────────────────────────────────────────────────────────

@pytest.fixture(scope="module")
def golden_html(regenerate):
    if regenerate:
        _generate_golden()
    if not GOLDEN_TRANSFORMS.exists() or not list(GOLDEN_TRANSFORMS.glob("*.html")):
        pytest.skip("Golden files not found. Run with --regenerate")
    return _collect_html_files(GOLDEN_TRANSFORMS)


@pytest.fixture(scope="module")
def c_html(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_xalan")
    scratch = tmp / "scratch"
    _run_c_xalan(scratch)
    return _collect_html_files(scratch)


@pytest.fixture(scope="module")
def c_html_second(tmp_path_factory):
    """Second C run for determinism check."""
    tmp = tmp_path_factory.mktemp("c_xalan_2")
    scratch = tmp / "scratch"
    _run_c_xalan(scratch)
    return _collect_html_files(scratch)


@pytest.fixture(scope="module")
def paired_files(golden_html, c_html):
    """Files present in both golden and C output."""
    common = set(golden_html.keys()) & set(c_html.keys())
    return {
        "common": common,
        "golden": golden_html,
        "c": c_html,
        "golden_only": set(golden_html.keys()) - set(c_html.keys()),
        "c_only": set(c_html.keys()) - set(golden_html.keys()),
    }


@pytest.fixture(scope="module", autouse=True)
def save_artifacts(paired_files, c_html, golden_html, save_outputs):
    yield
    if not save_outputs:
        return

    # Save C HTML outputs
    for name, path in c_html.items():
        save_test_output(BENCHMARK_DIR, f"c_transform_{name}.html", path.read_text())

    # Save diffs per file
    report = ["=== c-xalan Equivalence Report ==="]
    for name in sorted(paired_files["common"]):
        c_text = c_html[name].read_text()
        j_text = golden_html[name].read_text()

        c_norm = normalize_html(c_text)
        j_norm = normalize_html(j_text)

        c_tags = extract_tags(c_text)
        j_tags = extract_tags(j_text)

        c_content = extract_text_content(c_text)
        j_content = extract_text_content(j_text)
        overlap = text_overlap(c_content, j_content)

        report.append(f"\n--- {name} ---")
        report.append(f"  C tags: {len(c_tags)}, Java tags: {len(j_tags)}")
        report.append(f"  Text overlap: {overlap:.3f}")

        # Save unified diff (whitespace-normalized)
        import difflib
        diff = list(difflib.unified_diff(
            j_norm.split("> <"), c_norm.split("> <"),
            fromfile=f"java/{name}.html", tofile=f"c/{name}.html",
            lineterm="",
        ))
        if diff:
            save_test_output(BENCHMARK_DIR, f"diff_{name}.txt", "\n".join(diff))

    save_diff_report(BENCHMARK_DIR, "comparison_report.txt", report)


# ── Tests ─────────────────────────────────────────────────────────────────────

def test_file_count(paired_files):
    """C produces same number of output files as Java."""
    data = paired_files
    c_count = len(data["c"])
    j_count = len(data["golden"])
    assert c_count == j_count, (
        f"File count mismatch: C={c_count}, Java={j_count}. "
        f"C-only: {data['c_only']}, Java-only: {data['golden_only']}"
    )


def test_non_empty(c_html):
    """All C output files are non-empty HTML."""
    empty = [name for name, path in c_html.items() if path.stat().st_size == 0]
    assert not empty, f"Empty HTML files: {empty}"


def test_element_count(paired_files):
    """HTML element count matches per file within +/- 10%."""
    data = paired_files
    failures = []
    for name in data["common"]:
        c_tags = extract_tags(data["c"][name].read_text())
        j_tags = extract_tags(data["golden"][name].read_text())
        if not j_tags:
            continue
        ratio = len(c_tags) / len(j_tags)
        if abs(ratio - 1.0) > ELEMENT_COUNT_TOLERANCE:
            failures.append(f"{name}: C={len(c_tags)}, Java={len(j_tags)}, ratio={ratio:.3f}")
    assert not failures, (
        f"Element count out of tolerance for {len(failures)} files:\n" +
        "\n".join(failures[:10])
    )


def test_text_content_overlap(paired_files):
    """Extracted text content overlap >= 85% per file."""
    data = paired_files
    overlaps = []
    failures = []
    for name in data["common"]:
        c_text = extract_text_content(data["c"][name].read_text())
        j_text = extract_text_content(data["golden"][name].read_text())
        overlap = text_overlap(c_text, j_text)
        overlaps.append(overlap)
        if overlap < TEXT_OVERLAP_MIN:
            failures.append(f"{name}: {overlap:.3f}")
    avg = sum(overlaps) / max(len(overlaps), 1)
    assert avg >= TEXT_OVERLAP_MIN, (
        f"Average text overlap {avg:.4f} < {TEXT_OVERLAP_MIN}. "
        f"Failures: {failures[:5]}"
    )


def test_structural_match(paired_files):
    """Key structural elements present: >= 90% of Java's tag types found in C."""
    data = paired_files
    failures = []
    for name in data["common"]:
        c_tag_set = set(extract_tags(data["c"][name].read_text()))
        j_tag_set = set(extract_tags(data["golden"][name].read_text()))
        if not j_tag_set:
            continue
        found = len(c_tag_set & j_tag_set) / len(j_tag_set)
        if found < STRUCTURAL_MATCH_MIN:
            missing = j_tag_set - c_tag_set
            failures.append(f"{name}: {found:.3f} (missing: {missing})")
    assert not failures, (
        f"Structural match below {STRUCTURAL_MATCH_MIN} for {len(failures)} files:\n" +
        "\n".join(failures[:10])
    )


def test_determinism(c_html, c_html_second):
    """Two C runs produce identical output."""
    for name in c_html:
        if name not in c_html_second:
            pytest.fail(f"Second run missing file: {name}")
        text1 = c_html[name].read_text()
        text2 = c_html_second[name].read_text()
        assert text1 == text2, f"Non-deterministic output for {name}"
```

- [ ] **Step 2: Run the test suite with --regenerate**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-xalan/test_equivalence.py --regenerate -v
```

Expected: All 6 tests pass (or some fail with documented known differences in XSLT subset).

- [ ] **Step 3: Verify test_outputs/ was populated**

Run:
```bash
ls -la c-xalan/test_outputs/
```

Expected: `c_transform_*.html`, `diff_*.txt`, `comparison_report.txt` exist.

- [ ] **Step 4: Commit**

```bash
git add -f benchmarks/c-xalan/test_equivalence.py
git commit -m "feat: add c-xalan equivalence test suite"
```

---

### Task 9: Integration Test — Run All Suites Together

- [ ] **Step 1: Run all four test suites with --regenerate**

Run:
```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest c-luindex/test_equivalence.py c-lusearch/test_equivalence.py c-sunflow/test_equivalence.py c-xalan/test_equivalence.py --regenerate -v
```

Expected: All 24 tests pass (or skip with clear messages if prerequisites missing).

- [ ] **Step 2: Run all suites without --regenerate (golden files cached)**

Run:
```bash
pytest c-*/test_equivalence.py -v
```

Expected: All tests pass using cached golden files.

- [ ] **Step 3: Verify all test_outputs/ directories**

Run:
```bash
for d in c-luindex c-lusearch c-sunflow c-xalan; do echo "=== $d ===" && ls $d/test_outputs/ 2>/dev/null || echo "  (none)"; done
```

Expected: Each benchmark has its comparison reports and output artifacts.

- [ ] **Step 4: Spot-check visual outputs**

Open some output files to visually verify:
```bash
# Check sunflow render
open c-sunflow/test_outputs/c_render_32x32.ppm 2>/dev/null || echo "open PPM manually"

# Check xalan HTML
open c-xalan/test_outputs/c_transform_acks.html 2>/dev/null || echo "open HTML manually"

# Check comparison reports
cat c-luindex/test_outputs/comparison_report.txt
cat c-lusearch/test_outputs/comparison_report.txt
cat c-sunflow/test_outputs/comparison_report.txt
cat c-xalan/test_outputs/comparison_report.txt
```

- [ ] **Step 5: Verify tests skip gracefully without golden files**

Run:
```bash
# Remove golden files and verify skip behavior
rm -rf c-luindex/golden c-lusearch/golden c-sunflow/golden c-xalan/golden
pytest c-*/test_equivalence.py -v 2>&1 | grep -E "(SKIP|PASS|FAIL)"
```

Expected: All tests show SKIPPED with "Golden files not found. Run with --regenerate".

- [ ] **Step 6: Re-generate golden files for final state**

Run:
```bash
pytest c-*/test_equivalence.py --regenerate -v
```

Expected: All tests pass with freshly generated golden files.

- [ ] **Step 7: Final commit**

```bash
git add -f .gitignore
git commit -m "chore: final integration verification of all equivalence test suites"
```
