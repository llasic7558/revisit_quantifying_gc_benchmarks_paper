# benchmarks/cpp-xalan/test_cpp_xalan_equivalence.py
"""Small-size output-equivalence tests for cpp-xalan.

Two gates, run against the same 17-file DocBook/xmlspec.xsl corpus at `-s
small` (2 reps):

  Gate A (primary, cheapest, strongest): cpp-xalan vs c-xalan, byte-for-byte.
    Task 6's differential harness already proved cpp-xalan and c-xalan agree
    node-for-node on targeted cases. Here we additionally discovered (see
    _GENID_EXCEPTIONS below) that whole-corpus files can differ in exactly
    one respect: the numeric value generate-id() embeds in an `<a name=...>`
    anchor, because cpp-xalan's DOM (Dom.hpp, Task 2) models attributes as a
    value-type `Attribute{name,value}` field on Node — NOT as separate Node
    objects — so parsing an attribute does not consume the global monotonic
    node_id counter (Dom.cpp's g_next_node_id). c-xalan's DOMNode model does
    allocate a real node for every attribute (xml_parser.c: dom_create_node
    called for NODE_ATTRIBUTE at parse time), consuming a counter slot. This
    shifts the ordinal assigned to later element/text nodes by however many
    attributes preceded them in document order -- purely a label offset, not
    a structural or content difference. This is a deliberate consequence of
    the Task 2 DOM design (already flagged in XPath.cpp's AttrNodeCache
    comment for the attribute-axis case); it is not a cpp-only bug and is
    not something to "fix" by giving attributes real Node identity.

  Gate B (vs Java, normalized): cpp-xalan vs Java's javax.xml.transform
    reference (XalanTransformer.java), using the exact same generate-id()
    stripping + whitespace normalization c-xalan's own
    test_xalan_equivalence.py::test_html_normalized_match uses for its
    subset engine.
"""
import re
import subprocess
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    compile_java, run_java,
    normalize_html, save_test_output, save_diff_report,
)

HERE = Path(__file__).parent
BENCH_ROOT = HERE.parent
DATA = HERE / "data"
CPP_BIN = BENCH_ROOT / "build" / "cpp-xalan" / "cpp_xalan"
C_DIR = BENCH_ROOT / "c-xalan"
C_BIN = C_DIR / "xalan"

pytestmark = pytest.mark.skipif(
    not (DATA / "xmlspec.xsl").exists(),
    reason="cpp-xalan/data/xmlspec.xsl not set up "
           "(cp c-xalan/data/*.xml c-xalan/data/*.xsl cpp-xalan/data/)",
)

# generate-id() values are implementation-defined (a raw counter formatted
# as "N" + hex) and differ between engines -- strip before any cross-engine
# comparison. Same pattern as c-xalan/test_xalan_equivalence.py.
_GENID_RE = re.compile(r' name="(?:[Nn][0-9a-fA-F]+|id[0-9]+)"')


def _strip_genid(text):
    return _GENID_RE.sub(' name="GEN"', text)


def _comparable_html(text):
    """Normalize whitespace AND strip generate-id() values (Gate B)."""
    return _strip_genid(normalize_html(text))


def _xml_stems():
    stems = sorted(p.stem for p in DATA.glob("*.xml") if p.name != "index.xml")
    assert stems, "no input XML files under cpp-xalan/data"
    return stems


def _ensure_cpp_binary():
    if not CPP_BIN.exists():
        subprocess.run(
            ["cmake", "--build", "build", "--target", "cpp_xalan", "-j2"],
            cwd=BENCH_ROOT, check=True,
        )
    if not CPP_BIN.exists():
        pytest.skip(f"cpp_xalan binary not found after build: {CPP_BIN}")


def _ensure_c_binary():
    if not C_BIN.exists():
        subprocess.run(["make", "-C", str(C_DIR)], check=True, capture_output=True, text=True)
    if not C_BIN.exists():
        pytest.skip(f"c-xalan binary not found after make: {C_BIN}")


# ── Fixtures: run each engine once (module scope), reused by both gates ──────

@pytest.fixture(scope="module")
def cpp_out(tmp_path_factory):
    _ensure_cpp_binary()
    out_dir = tmp_path_factory.mktemp("cpp_xalan_small")
    result = subprocess.run(
        [str(CPP_BIN), "-s", "small", "--output", str(out_dir)],
        cwd=HERE, capture_output=True, text=True,
    )
    assert result.returncode == 0, f"cpp_xalan failed:\n{result.stdout}\n{result.stderr}"
    return out_dir


@pytest.fixture(scope="module")
def c_out(tmp_path_factory):
    _ensure_c_binary()
    out_dir = tmp_path_factory.mktemp("c_xalan_small")
    result = subprocess.run(
        [str(C_BIN), "-s", "small", "--output", str(out_dir)],
        cwd=C_DIR, capture_output=True, text=True,
    )
    assert result.returncode == 0, f"c-xalan failed:\n{result.stdout}\n{result.stderr}"
    return out_dir


@pytest.fixture(scope="module")
def java_out(tmp_path_factory):
    src = C_DIR / "XalanTransformer.java"
    compile_java(src, outdir=C_DIR)
    out_dir = tmp_path_factory.mktemp("java_xalan_small")
    run_java(str(C_DIR), "XalanTransformer", [str(DATA.resolve()), str(out_dir)])
    return out_dir


# ── Gate A: cpp-xalan vs c-xalan, byte-identical (with a narrow,
#    documented generate-id()-offset exception) ──────────────────────────────

def test_cpp_matches_c_xalan_byte_identical(cpp_out, c_out):
    stems = _xml_stems()
    hard_failures = []
    genid_only_diffs = []  # files whose only diff is the generate-id() offset
    report = ["=== Gate A: cpp-xalan vs c-xalan (small, -s small, 2 reps) ==="]

    for stem in stems:
        cpp_path = cpp_out / f"{stem}.html"
        c_path = c_out / f"{stem}.t0.html"
        assert cpp_path.exists(), f"missing cpp-xalan output: {cpp_path}"
        assert c_path.exists(), f"missing c-xalan output: {c_path}"

        cpp_bytes = cpp_path.read_bytes()
        c_bytes = c_path.read_bytes()

        if cpp_bytes == c_bytes:
            report.append(f"{stem}: byte-identical")
            continue

        # Not byte-identical -- check whether the *only* difference is the
        # generate-id() counter offset documented above.
        cpp_text = cpp_bytes.decode("utf-8", errors="replace")
        c_text = c_bytes.decode("utf-8", errors="replace")
        if _strip_genid(cpp_text) == _strip_genid(c_text):
            genid_only_diffs.append(stem)
            report.append(f"{stem}: differs ONLY in generate-id() counter offset (expected; see module docstring)")
            continue

        # Genuine, unexplained divergence -- this is a real failure.
        for i, (a, b) in enumerate(zip(cpp_text, c_text)):
            if a != b:
                ctx_cpp = cpp_text[max(0, i - 40):i + 40]
                ctx_c = c_text[max(0, i - 40):i + 40]
                hard_failures.append(
                    f"{stem}: first byte diff at offset {i}: "
                    f"cpp=...{ctx_cpp!r}... c=...{ctx_c!r}..."
                )
                break
        else:
            hard_failures.append(f"{stem}: length mismatch cpp={len(cpp_text)} c={len(c_text)}")

        diff_lines = [
            f"--- c-xalan/{stem}.t0.html",
            f"+++ cpp-xalan/{stem}.html",
        ]
        import difflib
        diff_lines += list(difflib.unified_diff(
            c_text.splitlines(), cpp_text.splitlines(), lineterm="",
        ))
        save_diff_report(HERE, f"gate_a_diff_{stem}.txt", diff_lines)

    report.append("")
    report.append(f"genid-only-offset files: {genid_only_diffs}")
    report.append(f"hard failures: {hard_failures}")
    save_diff_report(HERE, "gate_a_report.txt", report)

    assert not hard_failures, (
        f"{len(hard_failures)} file(s) differ from c-xalan for reasons OTHER "
        f"than the documented generate-id() offset:\n" + "\n".join(hard_failures)
    )


# ── Gate B: cpp-xalan vs Java, normalized (whitespace + generate-id()) ──────

def test_cpp_matches_java_normalized(cpp_out, java_out):
    stems = _xml_stems()
    failures = []
    report = ["=== Gate B: cpp-xalan vs Java XalanTransformer (normalized) ==="]

    for stem in stems:
        cpp_path = cpp_out / f"{stem}.html"
        java_path = java_out / f"{stem}.html"
        assert cpp_path.exists(), f"missing cpp-xalan output: {cpp_path}"
        assert java_path.exists(), f"missing Java output: {java_path}"

        cpp_text = cpp_path.read_text(errors="replace")
        java_text = java_path.read_text(errors="replace")

        cpp_norm = _comparable_html(cpp_text)
        java_norm = _comparable_html(java_text)

        if cpp_norm == java_norm:
            report.append(f"{stem}: normalized match")
            continue

        for i, (a, b) in enumerate(zip(cpp_norm, java_norm)):
            if a != b:
                ctx = cpp_norm[max(0, i - 30):i + 30]
                failures.append(f"{stem}: first diff at char {i}: ...{ctx}...")
                break
        else:
            failures.append(f"{stem}: length mismatch cpp={len(cpp_norm)} java={len(java_norm)}")

        save_test_output(HERE, f"gate_b_cpp_{stem}.html", cpp_text)
        save_test_output(HERE, f"gate_b_java_{stem}.html", java_text)
        import difflib
        diff_lines = list(difflib.unified_diff(
            java_norm.split("> <"), cpp_norm.split("> <"),
            fromfile=f"java/{stem}.html", tofile=f"cpp/{stem}.html", lineterm="",
        ))
        save_diff_report(HERE, f"gate_b_diff_{stem}.txt", diff_lines)

    report.append("")
    report.append(f"failures: {failures}")
    save_diff_report(HERE, "gate_b_report.txt", report)

    assert not failures, (
        f"{len(failures)}/{len(stems)} files differ from Java after normalization:\n"
        + "\n".join(failures[:5])
    )
