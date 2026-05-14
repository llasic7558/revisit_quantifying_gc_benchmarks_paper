"""Binary-search the smallest -Xmx (MiB) that runs a benchmark K times in a row.

Used to re-baseline minheap for benchmarks whose code/workload changed.
Caches results in perf_harness/minheap_cache.json.
"""
from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Callable

from perf_harness.command_builder import BuildContext, build_java_command
from perf_harness.registry import BenchmarkSpec, load_registry
from perf_harness.result_validation import has_hidden_java_failure

CACHE_PATH = Path("perf_harness/minheap_cache.json")


def binary_search_minheap(
    lo: int, hi: int, probe: Callable[[int], bool], k: int = 2,
) -> int | None:
    """Return the smallest M in [lo, hi] where probe(M) returns True K times in a row.

    First sweeps in powers of two from lo to hi to find any working value, then
    binary-searches within the bracket. None if no value <= hi works.
    """
    # Coarse sweep: doubling from lo until we find a working value.
    upper = None
    m = lo
    while m <= hi:
        if all(probe(m) for _ in range(k)):
            upper = m
            break
        m *= 2
    if upper is None:
        if all(probe(hi) for _ in range(k)):
            upper = hi
        else:
            return None

    # Binary search between upper/2 (or lo) and upper.
    left = max(lo, upper // 2)
    right = upper
    while left < right:
        mid = (left + right) // 2
        if all(probe(mid) for _ in range(k)):
            right = mid
        else:
            left = mid + 1
    return left


def _find_spec(registry: str, benchmark: str) -> BenchmarkSpec:
    matches = [s for s in load_registry(Path(registry)) if s.name == benchmark]
    if not matches:
        raise ValueError(f"benchmark {benchmark!r} not found in {registry}")
    return matches[0]


def _pin_prefix(cpu: int | None) -> list[str]:
    if cpu is None:
        return []
    if shutil.which("taskset") is None:
        raise RuntimeError("--cpu requires taskset in PATH")
    return ["taskset", "-c", str(cpu)]


def _run_dacapo(
    *,
    spec: BenchmarkSpec,
    java: str,
    jar: str,
    gc: str,
    size: str,
    mb: int,
    java_iters: int | None,
    cpu: int | None,
    timeout: int = 600,
) -> bool:
    ctx = BuildContext(java_path=java, dacapo_jar=jar, oracle_runner="")
    command = build_java_command(
        spec,
        gc=gc,
        size=size,
        ctx=ctx,
        heap_size=f"{mb}m",
        iter_override=java_iters,
    )
    cmd = _pin_prefix(cpu) + command.argv
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=timeout)
        if r.returncode != 0:
            return False
        return not has_hidden_java_failure({
            "lang": "java",
            "config": f"java-{gc}-Xmx{mb}m",
            "stdout_tail": (r.stdout or b"").decode("utf-8", errors="replace"),
            "stderr_tail": (r.stderr or b"").decode("utf-8", errors="replace"),
            "status": "ok",
        })
    except subprocess.TimeoutExpired:
        return False


def main() -> int:
    p = argparse.ArgumentParser(description="Probe minheap for a DaCapo benchmark.")
    p.add_argument("benchmark")
    p.add_argument("--registry", default="perf_harness/benchmarks.yaml")
    p.add_argument("--size", default="default")
    p.add_argument("--gc", default="g1", choices=["g1", "parallel", "zgc", "serial"])
    p.add_argument("--lo", type=int, default=16)
    p.add_argument("--hi", type=int, default=8192)
    p.add_argument("--k", type=int, default=2,
                   help="consecutive successes required at a heap size")
    p.add_argument("--java-iters", type=int, default=1,
                   help="DaCapo -n N for probes. Use 1 for single-iteration sweeps.")
    p.add_argument("--java", default="java")
    p.add_argument("--jar", default="dacapo-23.11-MR2-chopin.jar")
    p.add_argument("--cpu", type=int, default=None,
                   help="Optional taskset CPU. Default is unpinned, matching run_harness Java runs.")
    p.add_argument("--no-cache", action="store_true")
    args = p.parse_args()

    try:
        spec = _find_spec(args.registry, args.benchmark)
    except ValueError as e:
        print(e, file=sys.stderr)
        return 1

    cache = {}
    if CACHE_PATH.exists():
        cache = json.loads(CACHE_PATH.read_text())
    cache_key = (
        f"{args.benchmark}|{args.size}|{args.gc}|iters={args.java_iters}|"
        f"registry={Path(args.registry).name}|cpu={args.cpu if args.cpu is not None else 'none'}"
    )
    if cache_key in cache and not args.no_cache:
        print(f"cached: {cache[cache_key]} MiB", file=sys.stderr)
        print(cache[cache_key])
        return 0

    def probe(mb: int) -> bool:
        print(f"  probing {mb} MiB ...", file=sys.stderr, end=" ", flush=True)
        try:
            ok = _run_dacapo(
                spec=spec,
                java=args.java,
                jar=args.jar,
                gc=args.gc,
                size=args.size,
                mb=mb,
                java_iters=args.java_iters,
                cpu=args.cpu,
            )
        except (RuntimeError, ValueError) as e:
            print(f"error: {e}", file=sys.stderr)
            raise
        print("ok" if ok else "OOM/fail", file=sys.stderr)
        return ok

    result = binary_search_minheap(args.lo, args.hi, probe, k=args.k)
    if result is None:
        print(f"FAIL: no working heap up to {args.hi} MiB", file=sys.stderr)
        return 1

    cache[cache_key] = result
    CACHE_PATH.write_text(json.dumps(cache, indent=2, sort_keys=True))
    print(result)
    return 0


if __name__ == "__main__":
    sys.exit(main())
