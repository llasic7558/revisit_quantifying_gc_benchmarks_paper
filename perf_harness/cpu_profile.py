#!/usr/bin/env python3
"""Capture a Java CPU self-time profile and split it main vs library vs JDK.

Answers "how much of the run executes in the benchmark's own driver versus the
external library it drives?" by sampling the DaCapo JVM with JFR and attributing
each self-sample to its leaf frame's package.

Unlike the perf harness, this needs no Linux perf/taskset/`/proc`: JFR method
sampling is native on macOS, and the main-vs-library ratio is a property of the
workload + JIT, not the OS — so it is meaningful to run here. (Wall-clock/RSS are
not; keep those on Linux.)

Example:
    python3 -m perf_harness.cpu_profile --bench luindex --size small
    python3 -m perf_harness.cpu_profile --bench luindex,zxing --size default --iterations 5

Output (per benchmark), under perf_harness/results_cpu_split/:
    <bench>_<size>_cpu.json   buckets, percentages, and top self-time classes
plus a summary table on stdout.
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import subprocess
import sys
import time
from pathlib import Path

from perf_harness.cpu_parsers import (
    aggregate_execution_samples,
    build_classifier,
    bucket_percentages,
    workload_percentages,
)
from perf_harness.registry import load_registry


RESULTS_DIR = Path("perf_harness/results_cpu_split")
DACAPO_JAR = Path("dacapo-23.11-MR2-chopin.jar").resolve()
REGISTRY_PATH = Path("perf_harness/benchmarks.yaml")
# 'harness' is DaCapo measurement scaffolding (timing, input MD5); it is
# reported but excluded from the workload split.
BUCKET_ORDER = ["main", "library", "jdk", "harness"]
WORKLOAD_ORDER = ["main", "library", "jdk"]


def _jdk_bin(name: str, java_home: str | None = None) -> str:
    """Resolve a JDK tool (java/jfr). Uses an explicit java_home if given, then
    $JAVA_HOME, then macOS java_home, then the bare name on PATH (Linux/CI)."""
    java_home = java_home or os.environ.get("JAVA_HOME")
    if not java_home and sys.platform == "darwin":
        try:
            java_home = subprocess.check_output(
                ["/usr/libexec/java_home"], text=True
            ).strip()
        except (subprocess.CalledProcessError, FileNotFoundError):
            java_home = None
    if java_home:
        candidate = Path(java_home) / "bin" / name
        if candidate.exists():
            return str(candidate)
    return name


def _bucket_profile(jfr: str, jfr_path: Path, *, bench: str, dacapo_name: str,
                    size: str, iterations: int, jdk_version: str,
                    capture_wall: float) -> dict:
    """Parse an existing .jfr's ExecutionSample events and build the split dict."""
    proc = subprocess.Popen(
        [jfr, "print", "--events", "jdk.ExecutionSample", str(jfr_path)],
        stdout=subprocess.PIPE, text=True, bufsize=1,
    )
    try:
        result = aggregate_execution_samples(proc.stdout)
    finally:
        proc.stdout.close()
        proc.wait()

    classifier = build_classifier(dacapo_name)
    counts = {b: result.bucket(classifier).get(b, 0) for b in BUCKET_ORDER}
    pct = bucket_percentages(counts)
    workload_pct = workload_percentages(counts)
    return {
        "benchmark": bench,
        "dacapo_name": dacapo_name,
        "size": size,
        "iterations": iterations,
        "host": platform.node(),
        "jdk_version": jdk_version,
        "capture_wall_seconds": round(capture_wall, 2),
        "total_samples": result.total_samples,
        "bucket_samples": counts,
        "bucket_percent": {b: round(pct[b], 2) for b in BUCKET_ORDER},
        # Main-vs-library split of the actual workload (harness excluded).
        "workload_percent": {b: round(workload_pct[b], 2) for b in WORKLOAD_ORDER},
        "top_classes": result.top_classes(n=15),
        "jfr_file": str(jfr_path),
    }


def _lookup_spec(bench: str):
    for spec in load_registry(REGISTRY_PATH):
        if spec.name == bench:
            return spec
    return None


def capture_java_cpu(bench: str, size: str, iterations: int, out_dir: Path,
                     java_home: str | None = None,
                     jvm_args: list[str] | None = None,
                     dacapo_args: list[str] | None = None) -> dict:
    """Run a DaCapo benchmark under JFR method sampling; return the split.

    java_home selects an alternate JDK (some server benchmarks cap at Java 17/21);
    jvm_args are extra flags a benchmark needs (e.g. -Djava.security.manager=allow);
    dacapo_args are extra DaCapo harness args (e.g. -f 600 to raise the watchdog).
    """
    java = _jdk_bin("java", java_home)
    jfr = _jdk_bin("jfr", java_home)
    jfr_path = out_dir / f"{bench}_{size}.cpu.jfr"

    spec = _lookup_spec(bench)
    dacapo_name = spec.java.dacapo_name if spec else bench
    extra_args = list(spec.java.dacapo_args) if spec and spec.java.dacapo_args else []
    extra_args += dacapo_args or []

    jdk_version = subprocess.check_output(
        [java, "-version"], stderr=subprocess.STDOUT, text=True
    ).splitlines()[0]

    cmd = [
        java,
        # `profile` settings sample jdk.ExecutionSample at ~1kHz with stacks.
        f"-XX:StartFlightRecording=settings=profile,filename={jfr_path}",
        "-XX:FlightRecorderOptions=stackdepth=256",
        *(jvm_args or []),
        "-jar", str(DACAPO_JAR),
        "-s", size, "-n", str(iterations), "--no-validation",
        *extra_args, dacapo_name,
    ]
    t0 = time.monotonic()
    subprocess.run(cmd, check=True)
    capture_wall = time.monotonic() - t0

    return _bucket_profile(
        jfr, jfr_path, bench=bench, dacapo_name=dacapo_name, size=size,
        iterations=iterations, jdk_version=jdk_version, capture_wall=capture_wall,
    )


def reparse_jfr(bench: str, size: str, out_dir: Path) -> dict:
    """Re-bucket an existing capture without re-running the benchmark."""
    jfr_path = out_dir / f"{bench}_{size}.cpu.jfr"
    if not jfr_path.exists():
        raise FileNotFoundError(f"No capture to reparse: {jfr_path}")
    spec = _lookup_spec(bench)
    dacapo_name = spec.java.dacapo_name if spec else bench
    return _bucket_profile(
        _jdk_bin("jfr"), jfr_path, bench=bench, dacapo_name=dacapo_name,
        size=size, iterations=0, jdk_version="(reparsed)", capture_wall=0.0,
    )


def _print_table(profiles: list[dict]) -> None:
    # Workload split (harness excluded) is the paper-relevant main-vs-library
    # number; harness% is shown separately so its size stays visible.
    print(f"\n{'':32}| workload split (harness excl.) |")
    print(f"{'benchmark':<14}{'samples':>8}{'harness%':>10}  "
          f"{'main%':>7}{'library%':>9}{'jdk%':>6}")
    print("-" * 55)
    for p in profiles:
        h = p["bucket_percent"]["harness"]
        w = p["workload_percent"]
        print(
            f"{p['benchmark']:<14}{p['total_samples']:>8}{h:>10.1f}  "
            f"{w['main']:>7.1f}{w['library']:>9.1f}{w['jdk']:>6.1f}"
        )
    for p in profiles:
        if p["bucket_percent"]["harness"] >= 25.0:
            print(
                f"\nNote: {p['benchmark']} spent {p['bucket_percent']['harness']:.0f}% "
                f"of samples in harness scaffolding (input MD5 / setup). Raise "
                f"--iterations or --size to dilute it before quoting the split."
            )


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Split a DaCapo Java run into main-driver vs external-library "
                    "vs JDK self-time via JFR method sampling."
    )
    ap.add_argument("--bench", required=True,
                    help="Benchmark name or comma-separated list (e.g. luindex,zxing)")
    ap.add_argument("--size", default="small", help="DaCapo size: small|default|large")
    ap.add_argument("--iterations", type=int, default=3,
                    help="DaCapo -n iterations in one JVM; more dilutes startup/JIT "
                         "class-loading noise in the ratio (default 3)")
    ap.add_argument("--java-home", default=None,
                    help="Alternate JDK home (some server benchmarks cap at Java 17/21)")
    ap.add_argument("--jvm-arg", action="append", default=[], dest="jvm_args",
                    help="Extra JVM flag, repeatable (e.g. -Djava.security.manager=allow)")
    ap.add_argument("--dacapo-arg", action="append", default=[], dest="dacapo_args",
                    help="Extra DaCapo harness arg, repeatable (e.g. -f then 600)")
    ap.add_argument("--reparse", action="store_true",
                    help="Re-bucket existing .jfr captures without re-running")
    args = ap.parse_args()

    out_dir = RESULTS_DIR
    out_dir.mkdir(parents=True, exist_ok=True)

    profiles: list[dict] = []
    for bench in [b.strip() for b in args.bench.split(",") if b.strip()]:
        if args.reparse:
            profile = reparse_jfr(bench, args.size, out_dir)
        else:
            profile = capture_java_cpu(bench, args.size, args.iterations, out_dir,
                                       java_home=args.java_home, jvm_args=args.jvm_args,
                                       dacapo_args=args.dacapo_args)
        out_path = out_dir / f"{bench}_{args.size}_cpu.json"
        out_path.write_text(json.dumps(profile, indent=2))
        print(f"Wrote {out_path}")
        profiles.append(profile)

    _print_table(profiles)
    return 0


if __name__ == "__main__":
    sys.exit(main())
