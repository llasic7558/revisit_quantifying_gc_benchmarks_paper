"""Tests for oracle TSV schema parsing."""
from pathlib import Path
import tempfile, textwrap
import pytest

from validate_per_image import parse_oracle_tsv, OracleRow


def _write(contents: str) -> Path:
    f = tempfile.NamedTemporaryFile("w", suffix=".tsv", delete=False, encoding="utf-8")
    f.write(contents)
    f.close()
    return Path(f.name)


def test_parses_header_only():
    path = _write("path\tstatus\tformat\ttext\n")
    rows = list(parse_oracle_tsv(path))
    assert rows == []


def test_parses_single_decoded_row():
    path = _write(
        "path\tstatus\tformat\ttext\n"
        "benchmark/android-1/foo.png\tdecoded\tQR_CODE\thttp://example.com\n"
    )
    rows = list(parse_oracle_tsv(path))
    assert rows == [
        OracleRow("benchmark/android-1/foo.png", "decoded", "QR_CODE", "http://example.com")
    ]


def test_parses_not_found_row():
    path = _write(
        "path\tstatus\tformat\ttext\n"
        "blackbox/falsepositives/01.png\tnot_found\t\t\n"
    )
    rows = list(parse_oracle_tsv(path))
    assert rows == [OracleRow("blackbox/falsepositives/01.png", "not_found", "", "")]


def test_parses_multi_barcode_rows_shared_path():
    path = _write(
        "path\tstatus\tformat\ttext\n"
        "blackbox/multi-1/img.png\tdecoded\tEAN_13\t0001\n"
        "blackbox/multi-1/img.png\tdecoded\tQR_CODE\thello\n"
    )
    rows = list(parse_oracle_tsv(path))
    assert len(rows) == 2
    assert [r.path for r in rows] == ["blackbox/multi-1/img.png"] * 2
    assert [r.format for r in rows] == ["EAN_13", "QR_CODE"]


def test_unescapes_tab_newline_cr_in_text():
    path = _write(
        "path\tstatus\tformat\ttext\n"
        "x.png\tdecoded\tQR_CODE\tline1\\nline2\\there\\rend\n"
    )
    [row] = list(parse_oracle_tsv(path))
    assert row.text == "line1\nline2\there\rend"


def test_rejects_unknown_status():
    path = _write(
        "path\tstatus\tformat\ttext\n"
        "x.png\tmaybe\tQR_CODE\t\n"
    )
    with pytest.raises(ValueError, match="unknown status"):
        list(parse_oracle_tsv(path))


def test_rejects_missing_header():
    path = _write("x.png\tdecoded\tQR_CODE\tfoo\n")
    with pytest.raises(ValueError, match="missing header"):
        list(parse_oracle_tsv(path))


import subprocess, shutil

SCRIPT_DIR = Path(__file__).parent
ZXING_DIR = SCRIPT_DIR.parent
DACAPO = ZXING_DIR.parent / "dacapo-23.11-MR2-chopin"
ZXING_JAR = DACAPO / "jar" / "zxing" / "javase-3.5.2-jar-with-dependencies.jar"


def _compile_java_oracle(tmp_dir: Path) -> Path:
    """Compile gen_java_oracle.java into tmp_dir, return class directory."""
    src = SCRIPT_DIR / "gen_java_oracle.java"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        ["javac", "-cp", str(ZXING_JAR), "-d", str(tmp_dir), str(src)],
        check=True, capture_output=True, text=True,
    )
    return tmp_dir


@pytest.mark.skipif(shutil.which("javac") is None, reason="javac not installed")
def test_oracle_generator_emits_header_for_empty_dir(tmp_path):
    classes = _compile_java_oracle(tmp_path / "classes")
    empty = tmp_path / "empty"
    empty.mkdir()
    out = tmp_path / "out.tsv"
    subprocess.run(
        ["java", "-Dfile.encoding=UTF-8", "-Duser.language=en", "-Duser.country=US",
         "-cp", f"{ZXING_JAR}:{classes}",
         "GenJavaOracle", str(empty), str(out), str(empty)],
        check=True, capture_output=True, text=True,
    )
    assert out.read_text(encoding="utf-8") == "path\tstatus\tformat\ttext\n"


BENCHMARK_DIR = DACAPO / "dat" / "zxing" / "benchmark"
QRCODE_BLACKBOX = DACAPO / "dat" / "zxing" / "blackbox" / "qrcode-1"


@pytest.mark.skipif(not BENCHMARK_DIR.exists(), reason="DaCapo zxing data not present")
def test_oracle_generator_decodes_a_known_qr_image(tmp_path):
    classes = _compile_java_oracle(tmp_path / "classes")
    out = tmp_path / "out.tsv"
    subprocess.run(
        ["java", "-Dfile.encoding=UTF-8", "-Duser.language=en", "-Duser.country=US",
         "-cp", f"{ZXING_JAR}:{classes}",
         "GenJavaOracle", str(QRCODE_BLACKBOX), str(out), str(DACAPO / "dat" / "zxing")],
        check=True, capture_output=True, text=True,
    )
    rows = list(parse_oracle_tsv(out))
    assert len(rows) > 0, "expected at least one row from qrcode-1 directory"
    decoded = [r for r in rows if r.status == "decoded"]
    assert len(decoded) >= 15, f"expected ≥15 decodes in qrcode-1, got {len(decoded)}"
    assert all(r.format == "QR_CODE" for r in decoded), \
        f"unexpected non-QR formats: {[r.format for r in decoded if r.format != 'QR_CODE']}"


MULTI_QR_BLACKBOX = DACAPO / "dat" / "zxing" / "blackbox" / "multi-qrcode-1"


@pytest.mark.skipif(not MULTI_QR_BLACKBOX.exists(), reason="multi-qrcode-1 data not present")
def test_oracle_generator_emits_multiple_rows_for_multi_barcode_image(tmp_path):
    classes = _compile_java_oracle(tmp_path / "classes")
    out = tmp_path / "out.tsv"
    subprocess.run(
        ["java", "-Dfile.encoding=UTF-8", "-Duser.language=en", "-Duser.country=US",
         "-cp", f"{ZXING_JAR}:{classes}",
         "GenJavaOracle", str(MULTI_QR_BLACKBOX), str(out), str(DACAPO / "dat" / "zxing")],
        check=True, capture_output=True, text=True,
    )
    rows = list(parse_oracle_tsv(out))
    by_path = {}
    for r in rows:
        by_path.setdefault(r.path, []).append(r)
    multi = {p: rs for p, rs in by_path.items() if len(rs) > 1 and all(r.status == "decoded" for r in rs)}
    assert len(multi) >= 1, f"expected >=1 multi-decode in multi-qrcode-1, got {by_path}"
    for p, rs in multi.items():
        keys = [(r.format, r.text) for r in rs]
        assert keys == sorted(keys), f"{p}: rows not sorted by (format, text): {keys}"


SMALL_ORACLE = ZXING_DIR / "golden" / "small-oracle.tsv"


@pytest.mark.skipif(not SMALL_ORACLE.exists(), reason="run tools/regen_oracle.sh small first")
def test_small_oracle_has_18_decoded_paths():
    """Sanity-check: Java decodes exactly 18/22 at -s small; oracle must agree.

    Counts unique paths, not rows — one image can produce multiple decoded
    rows under GenericMultipleBarcodeReader.
    """
    rows = list(parse_oracle_tsv(SMALL_ORACLE))
    decoded_paths = {r.path for r in rows if r.status == "decoded"}
    not_found_paths = {r.path for r in rows if r.status == "not_found"}
    assert len(decoded_paths) == 18, f"expected 18 decoded-image paths, got {len(decoded_paths)}"
    assert len(not_found_paths) == 4, f"expected 4 not_found paths, got {len(not_found_paths)}"
    paths = {r.path for r in rows}
    assert len(paths) == 22, f"expected 22 unique paths, got {len(paths)}"
    assert decoded_paths.isdisjoint(not_found_paths)


DEFAULT_ORACLE = ZXING_DIR / "golden" / "default-oracle.tsv"


@pytest.mark.skipif(not DEFAULT_ORACLE.exists(), reason="run tools/regen_oracle.sh default first")
def test_default_oracle_covers_1254_images_and_963_decoded():
    """DaCapo -s default decodes exactly 963/1254. Oracle must agree on counts.

    Multi-barcode images may add extra rows beyond 1254 total; the invariants
    are:
      - unique paths == 1254
      - images with >=1 decoded row == 963 (matching Java's success count)
    """
    rows = list(parse_oracle_tsv(DEFAULT_ORACLE))
    paths = {r.path for r in rows}
    assert len(paths) == 1254, f"expected 1254 unique paths, got {len(paths)}"

    decoded_paths = {r.path for r in rows if r.status == "decoded"}
    not_found_paths = {r.path for r in rows if r.status == "not_found"}

    assert len(decoded_paths) == 963, f"expected 963 decoded-image paths, got {len(decoded_paths)}"
    assert len(not_found_paths) == 291, f"expected 291 not_found paths, got {len(not_found_paths)}"
    assert decoded_paths.isdisjoint(not_found_paths)


import hashlib


def _sha256(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


@pytest.mark.skipif(not SMALL_ORACLE.exists(), reason="regenerate small oracle first")
def test_small_oracle_is_byte_deterministic_across_three_runs(tmp_path):
    """Regenerate small-oracle.tsv three times; all three must be
    byte-identical to the committed golden file."""
    import shutil
    baseline = _sha256(SMALL_ORACLE)
    regen_script = SCRIPT_DIR / "regen_oracle.sh"
    target = ZXING_DIR / "golden" / "small-oracle.tsv"
    backup = tmp_path / "backup.tsv"
    shutil.copy2(target, backup)
    try:
        for i in range(3):
            subprocess.run(
                ["bash", str(regen_script), "small"],
                check=True, capture_output=True, text=True,
                cwd=str(ZXING_DIR.parent),
            )
            new_hash = _sha256(target)
            assert new_hash == baseline, \
                f"run {i}: regenerated small-oracle.tsv hash {new_hash} != baseline {baseline}"
    finally:
        shutil.copy2(backup, target)


import os


def _build_c_binary() -> Path:
    binary = ZXING_DIR / "zxing"
    subprocess.run(["make", "-C", str(ZXING_DIR)], check=True, capture_output=True, text=True)
    assert binary.exists(), "zxing binary was not built"
    return binary


@pytest.mark.skipif(not BENCHMARK_DIR.exists(), reason="DaCapo data missing")
def test_c_emit_oracle_tsv_produces_schema_compliant_output(tmp_path):
    binary = _build_c_binary()
    out = tmp_path / "c_small.tsv"
    subprocess.run(
        [str(binary), "-s", "small", "--emit-oracle-tsv", str(out)],
        cwd=str(ZXING_DIR),
        check=True, capture_output=True, text=True,
    )
    assert out.exists(), "--emit-oracle-tsv did not write the file"
    rows = list(parse_oracle_tsv(out))
    paths = {r.path for r in rows}
    assert len(paths) == 22, f"expected 22 unique paths, got {len(paths)}"
    assert all(r.status in {"decoded", "not_found"} for r in rows)


from validate_per_image import (
    diff_oracles, MismatchCategory, Mismatch, summarize
)


def test_diff_identical_oracles_has_no_mismatches(tmp_path):
    a = tmp_path / "a.tsv"
    b = tmp_path / "b.tsv"
    content = (
        "path\tstatus\tformat\ttext\n"
        "img1.png\tdecoded\tQR_CODE\thello\n"
        "img2.png\tnot_found\t\t\n"
    )
    a.write_text(content, encoding="utf-8")
    b.write_text(content, encoding="utf-8")
    mismatches = list(diff_oracles(a, b))
    assert mismatches == []


def test_diff_detects_missing_decode():
    java_rows = [OracleRow("x.png", "decoded", "QR_CODE", "hello")]
    c_rows = [OracleRow("x.png", "not_found", "", "")]
    mismatches = list(diff_oracles(java_rows, c_rows))
    assert len(mismatches) == 1
    assert mismatches[0].category == MismatchCategory.MISSING_DECODE
    assert mismatches[0].path == "x.png"


def test_diff_detects_false_positive():
    java_rows = [OracleRow("x.png", "not_found", "", "")]
    c_rows = [OracleRow("x.png", "decoded", "QR_CODE", "noise")]
    mismatches = list(diff_oracles(java_rows, c_rows))
    assert [m.category for m in mismatches] == [MismatchCategory.FALSE_POSITIVE]


def test_diff_detects_wrong_format():
    java_rows = [OracleRow("x.png", "decoded", "QR_CODE", "hello")]
    c_rows = [OracleRow("x.png", "decoded", "DATA_MATRIX", "hello")]
    mismatches = list(diff_oracles(java_rows, c_rows))
    assert [m.category for m in mismatches] == [MismatchCategory.WRONG_FORMAT]


def test_diff_detects_wrong_text():
    java_rows = [OracleRow("x.png", "decoded", "QR_CODE", "hello")]
    c_rows = [OracleRow("x.png", "decoded", "QR_CODE", "world")]
    mismatches = list(diff_oracles(java_rows, c_rows))
    assert [m.category for m in mismatches] == [MismatchCategory.WRONG_TEXT]


def test_diff_multi_barcode_missing_one_decode():
    java_rows = [
        OracleRow("m.png", "decoded", "EAN_13", "0001"),
        OracleRow("m.png", "decoded", "QR_CODE", "hello"),
    ]
    c_rows = [OracleRow("m.png", "decoded", "QR_CODE", "hello")]
    mismatches = list(diff_oracles(java_rows, c_rows))
    assert len(mismatches) == 1
    assert mismatches[0].category == MismatchCategory.MISSING_DECODE
    assert mismatches[0].path == "m.png"


def test_summarize_groups_by_category():
    mismatches = [
        Mismatch("a.png", MismatchCategory.MISSING_DECODE, "", ""),
        Mismatch("b.png", MismatchCategory.MISSING_DECODE, "", ""),
        Mismatch("c.png", MismatchCategory.FALSE_POSITIVE, "", ""),
    ]
    summary = summarize(mismatches)
    assert summary[MismatchCategory.MISSING_DECODE] == 2
    assert summary[MismatchCategory.FALSE_POSITIVE] == 1
    assert summary[MismatchCategory.WRONG_FORMAT] == 0


EXPECTED_SMALL_DIGEST   = "04f4a7b47096581eb50cee952eef21eacf609a22"
EXPECTED_DEFAULT_DIGEST = "4d8f1787b6f99db19a391449fe5284ffc7a75541"


@pytest.mark.skipif(not BENCHMARK_DIR.exists(), reason="DaCapo data missing")
def test_verify_digest_tool_reports_mismatch_cleanly_for_current_c(tmp_path):
    """verify_digest.sh should run cleanly and print the computed digest,
    even when it doesn't match the expected one (the current phase-0 state)."""
    binary = _build_c_binary()
    script = SCRIPT_DIR / "verify_digest.sh"
    result = subprocess.run(
        ["bash", str(script), "small"],
        cwd=str(ZXING_DIR.parent),
        capture_output=True, text=True,
    )
    assert result.returncode in (0, 1), \
        f"verify_digest.sh crashed (rc={result.returncode}):\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
    assert EXPECTED_SMALL_DIGEST in (result.stdout + result.stderr), \
        f"expected digest string not mentioned in output:\n{result.stdout}\n{result.stderr}"
