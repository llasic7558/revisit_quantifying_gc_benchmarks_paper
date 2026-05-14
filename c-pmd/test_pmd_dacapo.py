"""Direct comparison of c-pmd output against DaCapo PMD (Java) output.

Runs Java PMD and C PMD on the same input, then asserts identical violations.
Skips gracefully if Java or DaCapo data not available.
"""
import subprocess
import pytest
from pathlib import Path

BENCHMARK_DIR = Path(__file__).resolve().parent
ROOT_DIR = BENCHMARK_DIR.parent
DACAPO_DIR = ROOT_DIR / "dacapo-23.11-MR2-chopin"
JAVA_CP = str(DACAPO_DIR / "jar" / "pmd" / "*")
C_BINARY = BENCHMARK_DIR / "pmd"
INPUT_DIR = DACAPO_DIR / "dat" / "pmd" / "pmd-core" / "src" / "main" / "java" / "net" / "sourceforge" / "pmd" / "cli"


def normalize_report(text):
    """Extract violation lines, sorted for stable comparison."""
    lines = []
    for raw in text.splitlines():
        line = raw.rstrip("\r")
        if not line or line.startswith("Checked:") or line.startswith("PMD checked "):
            continue
        if "\t" not in line:
            continue
        lines.append(line)
    return sorted(lines)


def java_available():
    try:
        subprocess.run(["java", "-version"], capture_output=True, timeout=10)
        return True
    except (FileNotFoundError, subprocess.TimeoutExpired):
        return False


requires_java = pytest.mark.skipif(
    not java_available(), reason="Java not available"
)
requires_dacapo = pytest.mark.skipif(
    not INPUT_DIR.exists(), reason="DaCapo PMD data not found"
)
requires_binary = pytest.mark.skipif(
    not C_BINARY.exists(), reason="c-pmd binary not built"
)


@pytest.fixture(scope="module")
def java_report():
    report_path = Path("/tmp/java-pmd-small-dacapo-test.txt")
    result = subprocess.run(
        [
            "java", "-cp", JAVA_CP, "net.sourceforge.pmd.PMD",
            "-d", str(INPUT_DIR), "-t", "1", "-f", "text",
            "-language", "java", "-shortnames", "-failOnViolation", "false",
            "-rulesets", "java-comments", "-r", str(report_path),
        ],
        cwd=ROOT_DIR, capture_output=True, text=True, timeout=120,
    )
    assert result.returncode == 0, f"Java PMD failed: {result.stderr}"
    return normalize_report(report_path.read_text())


@pytest.fixture(scope="module")
def c_report():
    result = subprocess.run(
        [str(C_BINARY), "-s", "small", "-n", "1", "-t", "1"],
        capture_output=True, text=True, cwd=str(BENCHMARK_DIR), timeout=120,
    )
    assert result.returncode == 0, f"C pmd failed: {result.stderr}"
    report_path = BENCHMARK_DIR / "pmd-report.txt"
    assert report_path.exists(), "pmd-report.txt not produced"
    return normalize_report(report_path.read_text())


@requires_java
@requires_dacapo
@requires_binary
def test_violation_count_match(c_report, java_report):
    """C and Java produce the same number of violations."""
    assert len(c_report) == len(java_report), (
        f"Violation count: C={len(c_report)}, Java={len(java_report)}"
    )


@requires_java
@requires_dacapo
@requires_binary
def test_violations_identical(c_report, java_report):
    """Every violation line matches exactly (sorted)."""
    mismatches = []
    for i, (c, j) in enumerate(zip(c_report, java_report)):
        if c != j:
            mismatches.append(f"  line {i}: C={c!r}\n           Java={j!r}")
    extra_c = len(c_report) - len(java_report)
    if extra_c > 0:
        mismatches.append(f"  C has {extra_c} extra violations")
    elif extra_c < 0:
        mismatches.append(f"  Java has {-extra_c} extra violations")
    assert not mismatches, (
        f"{len(mismatches)} mismatches:\n" + "\n".join(mismatches[:10])
    )
