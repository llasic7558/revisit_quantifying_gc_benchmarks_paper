#!/usr/bin/env python3
"""Regression check for c-pmd small against the committed Java PMD golden."""

import difflib
import subprocess
import sys
from pathlib import Path


BENCHMARK_DIR = Path(__file__).resolve().parent
BINARY = BENCHMARK_DIR / "pmd"
ACTUAL_REPORT = BENCHMARK_DIR / "pmd-report.txt"
GOLDEN_REPORT = BENCHMARK_DIR / "golden" / "pmd-small-report.txt"


def normalize_report(path: Path) -> list[str]:
    lines = []
    for raw in path.read_text().splitlines():
        line = raw.rstrip("\r")
        if not line:
            continue
        if line.startswith("Checked:") or line.startswith("PMD checked "):
            continue
        if "\t" not in line:
            continue
        lines.append(line)
    return lines


def main() -> int:
    if not BINARY.exists():
        print(f"Missing benchmark binary: {BINARY}", file=sys.stderr)
        return 1
    if not GOLDEN_REPORT.exists():
        print(f"Missing golden report: {GOLDEN_REPORT}", file=sys.stderr)
        return 1

    result = subprocess.run(
        [str(BINARY), "-s", "small", "-n", "1", "-t", "1"],
        cwd=BENCHMARK_DIR,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        print("c-pmd small run failed", file=sys.stderr)
        if result.stdout:
            print(result.stdout, file=sys.stderr, end="")
        if result.stderr:
            print(result.stderr, file=sys.stderr, end="")
        return result.returncode

    if not ACTUAL_REPORT.exists():
        print(f"Expected report was not produced: {ACTUAL_REPORT}", file=sys.stderr)
        return 1

    actual = normalize_report(ACTUAL_REPORT)
    expected = normalize_report(GOLDEN_REPORT)
    if actual != expected:
        diff = "".join(
            difflib.unified_diff(
                expected,
                actual,
                fromfile=str(GOLDEN_REPORT),
                tofile=str(ACTUAL_REPORT),
                lineterm="\n",
            )
        )
        print("c-pmd small report drifted from the committed golden.", file=sys.stderr)
        print(f"expected={len(expected)} actual={len(actual)}", file=sys.stderr)
        if diff:
            print(diff, file=sys.stderr, end="")
        return 1

    print(f"test_small_golden.py: PASS ({len(actual)} violations)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
