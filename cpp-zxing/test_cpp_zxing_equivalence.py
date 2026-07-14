"""Equivalence: cpp-zxing TSV vs Java ZXing golden on the DaCapo small corpus.

zxing-cpp is a reimplementation of a newer ZXing than DaCapo's 3.5.2, so the
bar is measured hit/miss + decoded-text agreement (NOT byte-exact, NOT the
format-name string). Mirrors c-zxing/test_zxing_equivalence.py scoring.
"""
import csv, subprocess
from pathlib import Path
import pytest

HERE = Path(__file__).parent
DACAPO = HERE.parent / "dacapo-23.11-MR2-chopin"
SMALL_DIR = DACAPO / "dat" / "zxing" / "benchmark"
ZXING_JAR = DACAPO / "jar" / "zxing" / "javase-3.5.2-jar-with-dependencies.jar"
JAVA_SRC = HERE.parent / "c-zxing" / "JavaZxingDecoder.java"
BINARY = HERE.parent / "build" / "cpp-zxing" / "cpp_zxing"

HIT_MISS_MIN = 0.85
TEXT_MATCH_MIN = 0.85

pytestmark = pytest.mark.skipif(
    not SMALL_DIR.exists() or not ZXING_JAR.exists(),
    reason="DaCapo zxing corpus not checked out",
)


def _key(fp):
    p = Path(fp)
    return f"{p.parent.name}/{p.stem}"


def _strip(t):
    t = t.replace("\\n", "\n").replace("\\t", "\t").replace("\\r", "\r")
    while t.endswith(("\n", "\r")):
        t = t[:-1]
    return t


def _java_golden(tmp_path):
    tsv = tmp_path / "golden_small.tsv"
    subprocess.run(["javac", "-cp", str(ZXING_JAR), "-d", str(tmp_path), str(JAVA_SRC)],
                   check=True, capture_output=True, text=True)
    subprocess.run(["java", "-cp", f"{ZXING_JAR}:{tmp_path}", "JavaZxingDecoder",
                    str(SMALL_DIR), str(tsv)], check=True, capture_output=True, text=True)
    out = {}
    with open(tsv) as f:
        for row in csv.DictReader(f, delimiter="\t"):
            out[_key(row["filepath"])] = {
                "text": _strip(row["text"]),
                "found": row["format"] not in ("NOT_FOUND", "LOAD_ERROR"),
            }
    return out


def _cpp_results(tmp_path):
    assert BINARY.exists(), f"build cpp_zxing first: {BINARY}"
    tsv = tmp_path / "cpp_small.tsv"
    subprocess.run([str(BINARY), "-s", "small", "-o", str(tsv)],
                   cwd=str(HERE), check=True, capture_output=True, text=True)
    # Multi output: collapse to per-image found + first decoded text.
    out = {}
    with open(tsv) as f:
        for row in csv.DictReader(f, delimiter="\t"):
            k = _key(row["filepath"])
            found = row["format"] not in ("NOT_FOUND", "LOAD_ERROR")
            if k not in out:
                out[k] = {"text": _strip(row["text"]) if found else "", "found": found}
            elif found and not out[k]["found"]:
                out[k] = {"text": _strip(row["text"]), "found": True}
    return out


@pytest.fixture(scope="module")
def results(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("zxing_eq")
    return _java_golden(tmp), _cpp_results(tmp)


def test_image_count(results):
    java, cpp = results
    assert len(java) == len(cpp) == 22, f"java={len(java)} cpp={len(cpp)}"


def test_hit_miss_agreement(results):
    java, cpp = results
    common = set(java) & set(cpp)
    agree = sum(1 for k in common if java[k]["found"] == cpp[k]["found"])
    ratio = agree / len(common)
    print(f"\nhit/miss: {agree}/{len(common)} = {ratio:.1%}")
    assert ratio >= HIT_MISS_MIN, f"{ratio:.2%} < {HIT_MISS_MIN:.0%}"


def test_decoded_text_match(results):
    java, cpp = results
    both = [k for k in (set(java) & set(cpp)) if java[k]["found"] and cpp[k]["found"]]
    assert both, "no images decoded by both"
    m = sum(1 for k in both if java[k]["text"] == cpp[k]["text"])
    ratio = m / len(both)
    print(f"\ntext match: {m}/{len(both)} = {ratio:.1%}")
    for k in sorted(both):
        if java[k]["text"] != cpp[k]["text"]:
            print(f"  {k}: java={java[k]['text'][:40]!r} cpp={cpp[k]['text'][:40]!r}")
    assert ratio >= TEXT_MATCH_MIN, f"{ratio:.2%} < {TEXT_MATCH_MIN:.0%}"
