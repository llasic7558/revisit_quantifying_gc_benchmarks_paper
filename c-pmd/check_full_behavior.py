#!/usr/bin/env python3
"""Compare c-pmd against the full DaCapo PMD benchmark behavior."""

from __future__ import annotations

import argparse
import subprocess
import sys
from collections import Counter
from pathlib import Path


BENCHMARK_DIR = Path(__file__).resolve().parent
ROOT_DIR = BENCHMARK_DIR.parent
DACAPO_DIR = ROOT_DIR / "dacapo-23.11-MR2-chopin"
JAVA_CP = str(DACAPO_DIR / "jar" / "pmd" / "*")
C_BINARY = BENCHMARK_DIR / "pmd"
C_REPORT = BENCHMARK_DIR / "pmd-report.txt"

CONFIGS = {
    "small": {
        "input_dir": DACAPO_DIR / "dat" / "pmd" / "pmd-core" / "src" / "main" / "java" / "net" / "sourceforge" / "pmd" / "cli",
        "rulesets": "java-comments",
    },
    "default": {
        "input_dir": DACAPO_DIR / "dat" / "pmd" / "pmd-core",
        "rulesets": "java-basic,java-braces,java-clone,java-codesize,java-comments,java-controversial,java-design,java-empty,java-finalizers,java-imports,java-naming,java-optimizations",
    },
    "large": {
        "input_dir": DACAPO_DIR / "dat" / "pmd" / "eclipse",
        "rulesets": "java-basic,java-braces,java-clone,java-codesize,java-comments,java-controversial,java-design,java-empty,java-finalizers,java-imports,java-naming,java-optimizations",
    },
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--sizes",
        nargs="+",
        choices=tuple(CONFIGS.keys()),
        default=["small", "default", "large"],
        help="Benchmark sizes to compare",
    )
    parser.add_argument(
        "--top-rules",
        type=int,
        default=10,
        help="How many top missing/extra rules to print per size",
    )
    parser.add_argument(
        "--no-fail",
        action="store_true",
        help="Always exit 0 even when reports differ",
    )
    return parser.parse_args()


def parse_report(path: Path) -> list[tuple[str, int, str, str]]:
    rows = []
    for raw in path.read_text().splitlines():
        line = raw.rstrip("\r")
        if not line or line.startswith("Checked:") or line.startswith("PMD checked "):
            continue
        parts = line.split("\t")
        if len(parts) != 3:
            continue
        loc, rule, message = parts
        file_path, line_no, _ = loc.rsplit(":", 2)
        rows.append((file_path, int(line_no), rule.rstrip(":"), message))
    return rows


def run_java_reference(size: str) -> Path:
    cfg = CONFIGS[size]
    report = Path("/tmp") / f"java-pmd-{size}-report.txt"
    cmd = [
        "java",
        "-cp",
        JAVA_CP,
        "net.sourceforge.pmd.PMD",
        "-d",
        str(cfg["input_dir"]),
        "-t",
        "1",
        "-f",
        "text",
        "-language",
        "java",
        "-shortnames",
        "-failOnViolation",
        "false",
        "-rulesets",
        str(cfg["rulesets"]),
        "-r",
        str(report),
    ]
    result = subprocess.run(cmd, cwd=ROOT_DIR, capture_output=True, text=True)
    if result.returncode != 0:
        sys.stderr.write(f"Java PMD failed for {size}\n")
        if result.stdout:
            sys.stderr.write(result.stdout)
        if result.stderr:
            sys.stderr.write(result.stderr)
        raise SystemExit(result.returncode)
    return report


def run_c_reference(size: str) -> Path:
    cmd = [str(C_BINARY), "-s", size, "-n", "1", "-t", "1"]
    result = subprocess.run(cmd, cwd=BENCHMARK_DIR, capture_output=True, text=True)
    if result.returncode != 0:
        sys.stderr.write(f"c-pmd failed for {size}\n")
        if result.stdout:
            sys.stderr.write(result.stdout)
        if result.stderr:
            sys.stderr.write(result.stderr)
        raise SystemExit(result.returncode)
    return C_REPORT


def summarize(size: str, top_rules: int) -> tuple[int, int, int, int]:
    java_report = run_java_reference(size)
    c_report = run_c_reference(size)

    java_rows = parse_report(java_report)
    c_rows = parse_report(c_report)
    java_set = set(java_rows)
    c_set = set(c_rows)
    missing = java_set - c_set
    extra = c_set - java_set

    print(f"=== {size} ===")
    print(f"java_total {len(java_rows)}")
    print(f"c_total {len(c_rows)}")
    print(f"only_java {len(missing)}")
    print(f"only_c {len(extra)}")
    print(
        "top_missing_rules",
        Counter(rule for _, _, rule, _ in missing).most_common(top_rules),
    )
    print(
        "top_extra_rules",
        Counter(rule for _, _, rule, _ in extra).most_common(top_rules),
    )
    print()

    return len(java_rows), len(c_rows), len(missing), len(extra)


def main() -> int:
    args = parse_args()

    if not C_BINARY.exists():
        print(f"Missing benchmark binary: {C_BINARY}", file=sys.stderr)
        return 1

    mismatched = False
    for size in args.sizes:
        _, _, only_java, only_c = summarize(size, args.top_rules)
        if only_java or only_c:
            mismatched = True

    if mismatched and not args.no_fail:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
