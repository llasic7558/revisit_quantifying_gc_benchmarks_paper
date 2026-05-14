#!/usr/bin/env python3
"""
Allocator shootout: C luindex with different allocators vs Java DaCapo luindex with different GCs.

Measures wall-clock time and peak RSS for each configuration.
Outputs results as JSON for plotting.

Usage:
    python run_allocator_experiment.py
    python run_allocator_experiment.py --size default --runs 20
    python run_allocator_experiment.py --output results/allocator_shootout.json
"""

import argparse
import json
import os
import re
import subprocess
import sys
import time
import statistics
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
C_LUINDEX_DIR = SCRIPT_DIR / "c-luindex"
DACAPO_JAR = SCRIPT_DIR / "dacapo-23.11-MR2-chopin.jar"

# C allocator variants (binary name -> display name)
C_ALLOCATORS = [
    ("luindex",          "C (system malloc)"),
    ("luindex_tcmalloc", "C (tcmalloc)"),
    ("luindex_mimalloc", "C (mimalloc)"),
    ("luindex_jemalloc", "C (jemalloc)"),
]

# Java GC configurations (flag suffix -> display name)
JAVA_GCS = [
    ("G1GC",       "Java (G1GC)"),
    ("SerialGC",   "Java (SerialGC)"),
    ("ParallelGC", "Java (ParallelGC)"),
    ("ZGC",        "Java (ZGC)"),
]


def parse_passed_time(stdout: str) -> int | None:
    """Extract 'PASSED in NNN msec' from program output."""
    m = re.search(r'PASSED in (\d+) msec', stdout)
    return int(m.group(1)) if m else None


def parse_peak_rss(stderr: str) -> int | None:
    """Extract peak RSS from /usr/bin/time -l output (bytes on macOS)."""
    m = re.search(r'(\d+)\s+maximum resident set size', stderr)
    return int(m.group(1)) if m else None


def run_single(cmd: list[str], cwd: str | None = None) -> dict:
    """Run a single benchmark invocation with /usr/bin/time -l wrapper."""
    full_cmd = ["/usr/bin/time", "-l"] + cmd
    result = subprocess.run(
        full_cmd,
        capture_output=True,
        text=True,
        cwd=cwd,
    )

    time_ms = parse_passed_time(result.stdout)
    rss = parse_peak_rss(result.stderr)

    if time_ms is None:
        # Try stderr too (some programs print to stderr)
        time_ms = parse_passed_time(result.stderr)

    return {
        "time_ms": time_ms,
        "peak_rss_bytes": rss,
        "returncode": result.returncode,
        "stdout": result.stdout,
        "stderr": result.stderr,
    }


def run_c_config(binary: str, size: str, num_runs: int) -> dict:
    """Run a C luindex allocator variant num_runs times."""
    binary_path = C_LUINDEX_DIR / binary
    if not binary_path.exists():
        print(f"  SKIP: {binary_path} not found")
        return {"times_ms": [], "peak_rss_bytes": [], "skipped": True}

    times = []
    rss_values = []

    for i in range(num_runs):
        r = run_single([str(binary_path), "-s", size, "-n", "1"], cwd=str(C_LUINDEX_DIR))
        if r["returncode"] != 0:
            print(f"  Run {i+1}/{num_runs}: FAILED (rc={r['returncode']})")
            continue
        if r["time_ms"] is not None:
            times.append(r["time_ms"])
        if r["peak_rss_bytes"] is not None:
            rss_values.append(r["peak_rss_bytes"])
        print(f"  Run {i+1}/{num_runs}: {r['time_ms']}ms, "
              f"{r['peak_rss_bytes'] // 1024 if r['peak_rss_bytes'] else '?'}KB RSS")

    return {"times_ms": times, "peak_rss_bytes": rss_values}


def run_java_config(gc_name: str, size: str, num_runs: int) -> dict:
    """Run Java DaCapo luindex with a specific GC num_runs times."""
    if not DACAPO_JAR.exists():
        print(f"  SKIP: {DACAPO_JAR} not found")
        return {"times_ms": [], "peak_rss_bytes": [], "skipped": True}

    gc_flag = f"-XX:+Use{gc_name}"
    times = []
    rss_values = []

    for i in range(num_runs):
        cmd = ["java", gc_flag, "-jar", str(DACAPO_JAR),
               "luindex", "-s", size, "-n", "1", "-t", "1"]
        r = run_single(cmd)
        if r["returncode"] != 0:
            print(f"  Run {i+1}/{num_runs}: FAILED (rc={r['returncode']})")
            # Print first few lines of stderr for debugging
            for line in r["stderr"].split('\n')[:5]:
                if line.strip():
                    print(f"    {line.strip()}")
            continue
        if r["time_ms"] is not None:
            times.append(r["time_ms"])
        if r["peak_rss_bytes"] is not None:
            rss_values.append(r["peak_rss_bytes"])
        print(f"  Run {i+1}/{num_runs}: {r['time_ms']}ms, "
              f"{r['peak_rss_bytes'] // 1024 if r['peak_rss_bytes'] else '?'}KB RSS")

    return {"times_ms": times, "peak_rss_bytes": rss_values}


def summarize(data: dict) -> dict:
    """Add median/mean/stddev to a result dict."""
    for key in ["times_ms", "peak_rss_bytes"]:
        values = data.get(key, [])
        if len(values) >= 2:
            data[f"{key}_median"] = statistics.median(values)
            data[f"{key}_mean"] = statistics.mean(values)
            data[f"{key}_stdev"] = statistics.stdev(values)
        elif len(values) == 1:
            data[f"{key}_median"] = values[0]
            data[f"{key}_mean"] = values[0]
            data[f"{key}_stdev"] = 0
    return data


def main():
    parser = argparse.ArgumentParser(description="Allocator shootout benchmark")
    parser.add_argument("--size", default="small", help="Benchmark size (default: small)")
    parser.add_argument("--runs", type=int, default=10, help="Number of runs per config (default: 10)")
    parser.add_argument("--output", default=None, help="Output JSON path")
    parser.add_argument("--skip-build", action="store_true", help="Skip building C variants")
    args = parser.parse_args()

    if args.output is None:
        args.output = str(SCRIPT_DIR / "results" / "allocator_shootout.json")

    # Build C allocator variants
    if not args.skip_build:
        print("Building C allocator variants...")
        r = subprocess.run(["make", "allocator-variants"], cwd=str(C_LUINDEX_DIR),
                           capture_output=True, text=True)
        if r.returncode != 0:
            print(f"Build failed:\n{r.stderr}")
            sys.exit(1)
        print(r.stdout.strip())
        print()

    results = {}

    # Run C allocator configs
    for binary, display_name in C_ALLOCATORS:
        print(f"=== {display_name} ===")
        data = run_c_config(binary, args.size, args.runs)
        results[display_name] = summarize(data)
        print()

    # Run Java GC configs
    for gc_name, display_name in JAVA_GCS:
        print(f"=== {display_name} ===")
        data = run_java_config(gc_name, args.size, args.runs)
        results[display_name] = summarize(data)
        print()

    # Save results
    output = {
        "metadata": {
            "date": time.strftime("%Y-%m-%d %H:%M:%S"),
            "size": args.size,
            "runs": args.runs,
            "benchmark": "luindex",
        },
        "results": results,
    }

    output_path = Path(args.output)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with open(output_path, "w") as f:
        json.dump(output, f, indent=2)
    print(f"Results saved to {output_path}")

    # Print summary table
    print("\n" + "=" * 72)
    print(f"{'Configuration':<22} {'Median ms':>10} {'Stdev':>8} {'RSS MB':>10}")
    print("-" * 72)
    for name, data in results.items():
        if data.get("skipped"):
            print(f"{name:<22} {'SKIPPED':>10}")
            continue
        med = data.get("times_ms_median", 0)
        std = data.get("times_ms_stdev", 0)
        rss_med = data.get("peak_rss_bytes_median", 0) / (1024 * 1024)
        print(f"{name:<22} {med:>10.1f} {std:>8.1f} {rss_med:>10.1f}")
    print("=" * 72)


if __name__ == "__main__":
    main()
