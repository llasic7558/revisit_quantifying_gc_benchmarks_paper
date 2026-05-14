#!/usr/bin/env python3
"""Capture Java and C allocation profiles for one benchmark.

Produces two JSON files under perf_harness/results_alloc_fidelity/:
- <bench>_<size>_java.json
- <bench>_<size>_c.json

Example:
    python3 -m perf_harness.alloc_profile \\
        --bench xalan --size default --mode exact --side both

Side selection:
    --side java  : only capture Java (JFR or GC log)
    --side c     : only capture C (--alloc-stats + RSS poller)
    --side both  : default

Mode selection (Java only):
    --mode exact     : JFR with -XX:-UseTLAB (deep-dive)
    --mode aggregate : -Xlog:gc* only (sanity-check)
"""
from __future__ import annotations

import argparse
import json
import platform
import subprocess
import sys
import time
from pathlib import Path

from perf_harness.alloc_parsers import (
    JavaAllocProfile, CAllocProfile, SizeHistogram,
    aggregate_jfr_event_lines, parse_gc_log, parse_c_alloc_stats,
)
from perf_harness.registry import load_registry
from perf_harness.rss_poller import RssPoller


RESULTS_DIR = Path("perf_harness/results_alloc_fidelity")
JFC_FILE = Path("perf_harness/alloc-capture.jfc").resolve()
DACAPO_JAR = Path("dacapo-23.11-MR2-chopin.jar").resolve()
REGISTRY_PATH = Path("perf_harness/benchmarks.yaml")


def _lookup_bench(bench: str):
    """Return the BenchmarkSpec for the named benchmark."""
    specs = load_registry(REGISTRY_PATH)
    for spec in specs:
        if spec.name == bench:
            return spec
    available = [s.name for s in specs]
    raise KeyError(
        f"Benchmark '{bench}' not found in registry. Available: {available}"
    )


def capture_java_exact(bench: str, size: str, out_dir: Path) -> JavaAllocProfile:
    """Run Java with JFR + -XX:-UseTLAB. Parse to JavaAllocProfile."""
    jfr_path = out_dir / f"{bench}_{size}.jfr"
    gc_log_path = out_dir / f"{bench}_{size}_java.gc.log"

    jdk_version = subprocess.check_output(
        ["java", "-version"], stderr=subprocess.STDOUT, text=True
    ).splitlines()[0]

    cmd = [
        "taskset", "-c", "0",
        "java",
        "-XX:-UseTLAB",
        "-XX:+UnlockDiagnosticVMOptions",
        # disk=true streams to file (default ring-buffer drops events at maxsize).
        # maxsize=4g leaves headroom for the highest-allocation deep-dives.
        f"-XX:StartFlightRecording=settings={JFC_FILE},filename={jfr_path},disk=true,maxsize=4g",
        "-XX:FlightRecorderOptions=stackdepth=64",
        f"-Xlog:gc*:file={gc_log_path}:time,level,tags",
        "-jar", str(DACAPO_JAR), "-s", size, "-n", "1", "--no-validation", bench,
    ]
    t0 = time.monotonic()
    subprocess.run(cmd, check=True)
    capture_wall = time.monotonic() - t0

    # Parse JFR — stream the text format (the JSON output for millions of events
    # would be ~10x the binary file size and OOM the parser).
    jfr_proc = subprocess.Popen(
        ["jfr", "print",
         "--events", "jdk.ObjectAllocationOutsideTLAB,jdk.ObjectAllocationInNewTLAB",
         str(jfr_path)],
        stdout=subprocess.PIPE, text=True, bufsize=1,
    )
    try:
        jfr_result = aggregate_jfr_event_lines(jfr_proc.stdout)
    finally:
        jfr_proc.stdout.close()
        jfr_proc.wait()

    # Drop-event check
    summary_text = subprocess.check_output(
        ["jfr", "summary", str(jfr_path)], text=True
    )
    drop_events = 0
    for line in summary_text.splitlines():
        if "dropped" in line.lower() or "lost" in line.lower():
            parts = [p for p in line.split() if p.isdigit()]
            if parts:
                drop_events += int(parts[0])

    # Parse GC log for cross-check
    gc_text = gc_log_path.read_text()
    gc_result = parse_gc_log(gc_text)

    jfr_gc_agreement = (
        jfr_result.total_bytes / gc_result.total_alloc_bytes
        if gc_result.total_alloc_bytes > 0 else None
    )

    return JavaAllocProfile(
        benchmark=bench, size=size, mode="exact",
        host=platform.node(), jdk_version=jdk_version,
        capture_wall_seconds=capture_wall,
        total_alloc_count=jfr_result.total_count,
        total_alloc_bytes=jfr_result.total_bytes,
        peak_heap_bytes=gc_result.peak_heap_bytes,
        gc_count=gc_result.gc_count,
        size_histogram=jfr_result.histogram,
        top_types_by_bytes=jfr_result.top_types_by_bytes(n=5),
        jfr_gc_bytes_agreement=jfr_gc_agreement,
        jfr_drop_events=drop_events,
    )


def capture_java_aggregate(bench: str, size: str, out_dir: Path) -> JavaAllocProfile:
    """Run Java with -Xlog:gc*. Parse to JavaAllocProfile (aggregate mode)."""
    gc_log_path = out_dir / f"{bench}_{size}_java.gc.log"

    jdk_version = subprocess.check_output(
        ["java", "-version"], stderr=subprocess.STDOUT, text=True
    ).splitlines()[0]

    cmd = [
        "taskset", "-c", "0",
        "java",
        f"-Xlog:gc*,gc+heap=info:file={gc_log_path}:time,level,tags",
        "-jar", str(DACAPO_JAR), "-s", size, "-n", "1", "--no-validation", bench,
    ]
    t0 = time.monotonic()
    subprocess.run(cmd, check=True)
    capture_wall = time.monotonic() - t0

    gc_text = gc_log_path.read_text()
    gc_result = parse_gc_log(gc_text)

    return JavaAllocProfile(
        benchmark=bench, size=size, mode="aggregate",
        host=platform.node(), jdk_version=jdk_version,
        capture_wall_seconds=capture_wall,
        total_alloc_count=None,
        total_alloc_bytes=gc_result.total_alloc_bytes,
        peak_heap_bytes=gc_result.peak_heap_bytes,
        gc_count=gc_result.gc_count,
        size_histogram=None, top_types_by_bytes=None,
        jfr_gc_bytes_agreement=None, jfr_drop_events=None,
    )


def capture_c(bench: str, size: str, out_dir: Path) -> CAllocProfile:
    """Run the C benchmark with --alloc-stats, poll RSS, parse output."""
    spec = _lookup_bench(bench)
    c_entry = spec.c
    cwd = Path(c_entry.cwd).resolve()
    binary = cwd / c_entry.binary.lstrip("./")

    stdout_path = out_dir / f"{bench}_{size}_c.stdout.txt"
    stderr_path = out_dir / f"{bench}_{size}_c.stderr.txt"

    with open(stdout_path, "w") as out_f, open(stderr_path, "w") as err_f:
        proc = subprocess.Popen(
            ["taskset", "-c", "0", str(binary), "-s", size, "--alloc-stats"],
            cwd=cwd, stdout=out_f, stderr=err_f,
        )
        poller = RssPoller(proc.pid, interval_ms=100, track_descendants=True)
        poller.start()
        proc.wait()
        poller.stop()

    stdout = stdout_path.read_text()
    stderr = stderr_path.read_text()
    parse_result = parse_c_alloc_stats(stdout + "\n" + stderr)

    peak_rss_kb = poller.peak_rss_kb()
    peak_rss_bytes = peak_rss_kb * 1024 if peak_rss_kb is not None else 0

    return CAllocProfile(
        benchmark=bench, size=size,
        total_alloc_count=parse_result.total_alloc_count,
        total_alloc_bytes=parse_result.total_alloc_bytes,
        size_histogram=parse_result.size_histogram or SizeHistogram(0, 0, 0, 0, 0),
        peak_rss_bytes=peak_rss_bytes,
    )


def main() -> int:
    ap = argparse.ArgumentParser(
        description="Capture Java (JFR/GC-log) and C (--alloc-stats) allocation profiles."
    )
    ap.add_argument("--bench", required=True, help="Benchmark name (e.g. xalan, biojava)")
    ap.add_argument("--size", default="default", help="DaCapo size: small|default|large")
    ap.add_argument("--mode", choices=["exact", "aggregate"], default="aggregate",
                    help="Java capture mode: exact (JFR+-XX:-UseTLAB) or aggregate (GC log only)")
    ap.add_argument("--side", choices=["java", "c", "both"], default="both",
                    help="Which side to capture: java, c, or both (default)")
    args = ap.parse_args()

    out_dir = RESULTS_DIR
    out_dir.mkdir(parents=True, exist_ok=True)

    if args.side in ("java", "both"):
        if args.mode == "exact":
            java = capture_java_exact(args.bench, args.size, out_dir)
        else:
            java = capture_java_aggregate(args.bench, args.size, out_dir)
        out_path = out_dir / f"{args.bench}_{args.size}_java.json"
        out_path.write_text(json.dumps(java.to_json(), indent=2))
        print(f"Wrote {out_path}")

    if args.side in ("c", "both"):
        c = capture_c(args.bench, args.size, out_dir)
        out_path = out_dir / f"{args.bench}_{args.size}_c.json"
        out_path.write_text(json.dumps(c.to_json(), indent=2))
        print(f"Wrote {out_path}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
