# benchmarks/c-xalan/test_equivalence.py
"""Equivalence tests: C xalan vs Java javax.xml.transform XSLT output."""
import difflib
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

import os
BENCHMARK_DIR = Path(__file__).parent
XALAN_BIN = BENCHMARK_DIR / os.environ.get("BINARY", "./xalan").lstrip("./")
XALAN_ENGINE = os.environ.get("XALAN_ENGINE")
DATA_DIR = BENCHMARK_DIR / "data"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
GOLDEN_TRANSFORMS = GOLDEN_DIR / "transform_outputs"

# Thresholds
# C implements a core XSLT subset; Java's javax.xml.transform is full-spec.
# Differences in whitespace handling, attribute ordering, and advanced XSLT
# features are expected. Thresholds reflect this.
TEXT_OVERLAP_MIN = 0.95
STRUCTURAL_MATCH_MIN = 0.95
MIN_ELEMENT_COUNT = 10  # both must produce at least this many tags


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
    """Run C xalan and return stdout."""
    _ensure_c_binary()
    _ensure_data()
    scratch_dir.mkdir(parents=True, exist_ok=True)
    cmd = [str(XALAN_BIN), "-s", "small", "--output", str(scratch_dir), "-t", "1"]
    if XALAN_ENGINE:
        cmd.extend(["--engine", XALAN_ENGINE])
    result = subprocess.run(
        cmd,
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR),
    )
    if result.returncode != 0:
        raise RuntimeError(f"C xalan failed:\n{result.stderr}\n{result.stdout}")
    return result.stdout


def _collect_html_files(directory, pattern="*.html"):
    """Collect HTML files, keyed by base name (without thread suffix)."""
    files = {}
    for p in sorted(Path(directory).glob(pattern)):
        name = p.stem
        # Strip thread suffix if present (e.g., "acks.t0" -> "acks")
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

    # Save diffs and report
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
    """Both C and Java produce non-trivial HTML output (>= 10 tags per file).

    C's core XSLT subset produces fundamentally different structure from
    Java's full javax.xml.transform, so we validate that both produce
    meaningful output rather than requiring matching counts.
    """
    data = paired_files
    c_failures = []
    j_failures = []
    for name in data["common"]:
        c_count = len(extract_tags(data["c"][name].read_text()))
        j_count = len(extract_tags(data["golden"][name].read_text()))
        if c_count < MIN_ELEMENT_COUNT:
            c_failures.append(f"{name}: {c_count} tags")
        if j_count < MIN_ELEMENT_COUNT:
            j_failures.append(f"{name}: {j_count} tags")
    assert not c_failures, f"C produced too few tags: {c_failures}"
    assert not j_failures, f"Java produced too few tags: {j_failures}"


def test_text_content_overlap(paired_files):
    """Extracted text content overlap >= 85% average across files."""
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


def test_html_normalized_match(paired_files):
    """Normalized HTML matches after stripping generate-id() values.

    Java and C produce different generate-id() values (implementation-defined),
    so we strip name="..." attributes produced by generate-id() before comparing.
    """
    import html
    import re
    data = paired_files
    failures = []
    # Strip generated ID attributes from generate-id(); values are
    # implementation-defined and differ between Xalan-J, libxslt, and subset.
    id_re = re.compile(r' name="(?:[Nn][0-9a-fA-F]+|id[0-9]+)"')

    def comparable_html(text):
        norm = normalize_html(text)
        if XALAN_ENGINE == "libxslt":
            norm = normalize_html(html.unescape(norm).replace("\xa0", " "))
        return id_re.sub(' name="GEN"', norm)

    for name in data["common"]:
        c_norm = comparable_html(data["c"][name].read_text())
        j_norm = comparable_html(data["golden"][name].read_text())
        if c_norm != j_norm:
            for i, (c_ch, j_ch) in enumerate(zip(c_norm, j_norm)):
                if c_ch != j_ch:
                    ctx = c_norm[max(0, i - 30):i + 30]
                    failures.append(f"{name}: first diff at char {i}: ...{ctx}...")
                    break
            else:
                failures.append(f"{name}: length mismatch C={len(c_norm)} Java={len(j_norm)}")
    assert not failures, (
        f"{len(failures)}/{len(data['common'])} files differ after normalization:\n" +
        "\n".join(failures[:5])
    )


def test_determinism(c_html, c_html_second):
    """Two C runs produce identical output."""
    for name in c_html:
        if name not in c_html_second:
            pytest.fail(f"Second run missing file: {name}")
        text1 = c_html[name].read_text()
        text2 = c_html_second[name].read_text()
        assert text1 == text2, f"Non-deterministic output for {name}"
