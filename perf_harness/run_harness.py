#!/usr/bin/env python3
"""perf_harness — collect perf-stat + RSS metrics for C and Java DaCapo benchmarks.

Run from benchmarks/ on a Linux host:
    python3 -m perf_harness.run_harness --size small --trials 5

See README.md for full host setup.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

from perf_harness.command_builder import (
    BuildContext,
    Command,
    GC_FLAGS,
    build_c_command,
    build_java_command,
    build_oracle_gc_command,
)
from perf_harness.registry import BenchmarkSpec, filter_by_tag, load_registry
from perf_harness.result_validation import has_hidden_java_failure
from perf_harness.runner import run_one
from perf_harness.trial_loop import run_trials


_COMMON_EVENTS = [
    "task-clock",
    "cycles",
    "instructions",
    "page-faults",
    "minor-faults",
    "major-faults",
    "context-switches",
    "cpu-migrations",
]

# x86-specific cache/TLB events
_X86_EVENTS = [
    "cache-references",
    "cache-misses",
    "LLC-loads",
    "LLC-load-misses",
    "dTLB-load-misses",
    "iTLB-load-misses",
    "branch-instructions",
    "branch-misses",
]

# ARM (aarch64) PMU events available on the remote Cortex-A72 host.  Keep
# these separate from the x86 names so summary/plot aliases can distinguish
# the hardware-specific locality counters.
_ARM64_EVENTS = [
    "cache-references",
    "cache-misses",
    "L1-dcache-loads",
    "L1-dcache-load-misses",
    "L1-icache-loads",
    "L1-icache-load-misses",
    "dTLB-load-misses",
    "iTLB-load-misses",
    "l1d_cache",
    "l1d_cache_refill",
    "l1d_tlb_refill",
    "l1i_cache",
    "l1i_cache_refill",
    "l1i_tlb_refill",
    "l2d_cache",
    "l2d_cache_refill",
    "mem_access",
    "bus_access",
    "br_pred",
    "br_mis_pred",
]


def _detect_perf_events() -> str:
    arch = platform.machine()
    if arch in ("aarch64", "arm64"):
        return ",".join(_COMMON_EVENTS + _ARM64_EVENTS)
    return ",".join(_COMMON_EVENTS + _X86_EVENTS)


def _build_perf_prefix() -> list[str]:
    if shutil.which("perf") is None:
        return []
    return ["perf", "stat", "-x,", "-e", _detect_perf_events()]


def _build_pin_prefix(cpu: int) -> list[str]:
    prefix: list[str] = []
    if shutil.which("taskset"):
        prefix += ["taskset", "-c", str(cpu)]
    if shutil.which("schedtool"):
        prefix = ["schedtool", "-R", "-p", "1", "-e"] + prefix
    return prefix


def _warm_page_cache(patterns: list[str], base: Path) -> None:
    """Read files matching glob patterns into the OS page cache."""
    import glob as globmod
    for pat in patterns:
        for filepath in sorted(globmod.glob(str(base / pat))):
            try:
                with open(filepath, "rb") as f:
                    while f.read(1 << 20):  # 1MB chunks
                        pass
            except OSError:
                pass


def _git_sha(path: Path) -> str | None:
    try:
        out = subprocess.check_output(
            ["git", "-C", str(path), "rev-parse", "HEAD"], stderr=subprocess.DEVNULL
        )
        return out.decode().strip()
    except (subprocess.CalledProcessError, FileNotFoundError):
        return None


def write_run_info(out_dir: Path, args: argparse.Namespace) -> None:
    info = {
        "started_utc": dt.datetime.utcnow().isoformat() + "Z",
        "kernel": platform.platform(),
        "cpu_model": _read_cpu_model(),
        "java_path": args.java_path,
        "java_version": _java_version(args.java_path),
        "git_sha_benchmarks": _git_sha(Path.cwd()),
        "git_sha_corretto": _git_sha(Path("../corretto-25")) if args.with_oracle_gc else None,
        "args": vars(args),
    }
    (out_dir / "run_info.txt").write_text(json.dumps(info, indent=2))


def _read_cpu_model() -> str:
    try:
        with open("/proc/cpuinfo") as f:
            for line in f:
                if line.startswith("model name"):
                    return line.split(":", 1)[1].strip()
    except FileNotFoundError:
        pass
    return platform.processor() or "unknown"


def _java_version(java_path: str) -> str:
    try:
        out = subprocess.check_output(
            [java_path, "-version"], stderr=subprocess.STDOUT
        )
        return out.decode().splitlines()[0]
    except (subprocess.CalledProcessError, FileNotFoundError):
        return "unknown"


def _expected_seconds(spec: BenchmarkSpec, lang: str, size: str) -> int:
    table = spec.c.expected_seconds if lang == "c" else spec.java.expected_seconds
    return table.get(size, 60)


def _enumerate_configs(spec: BenchmarkSpec, args: argparse.Namespace) -> list[tuple[str, str]]:
    configs: list[tuple[str, str]] = []

    # ASan correctness-only short-circuits everything else on the C side.
    if getattr(args, "asan_correctness_only", False):
        return [("c-asan-correctness", "c")]

    requested_opts = [o.strip() for o in args.opt_levels.split(",") if o.strip()]
    full_opt_sweep = sorted(requested_opts) != ["O2"]

    for alloc in args.c_allocators.split(","):
        alloc = alloc.strip()
        if not alloc or alloc not in spec.c.allocator_variants:
            continue
        for opt in requested_opts:
            if opt not in spec.c.opt_levels:
                continue
            if full_opt_sweep:
                configs.append((f"c-{opt}-{alloc}", "c"))
            else:
                configs.append((f"c-{alloc}", "c"))   # back-compat label

    if getattr(args, "with_asan", False) and spec.c.asan:
        for opt in requested_opts:
            if opt in spec.c.opt_levels:
                configs.append((f"c-{opt}-asan", "c"))

    heap_sizes = [h.strip() for h in args.java_heap_sizes.split(",") if h.strip()] if args.java_heap_sizes else []
    for gc in args.java_configs.split(","):
        gc = gc.strip()
        if gc and gc in GC_FLAGS:
            if heap_sizes:
                for hs in heap_sizes:
                    configs.append((f"java-{gc}-Xmx{hs}", "java"))
            else:
                configs.append((f"java-{gc}", "java"))
    if args.with_oracle_gc and spec.java.oracle_csv:
        configs.append(("java-oracle-gc", "oracle"))
    return configs


def _binary_exists(
    spec: BenchmarkSpec,
    allocator: str = "glibc",
    opt_level: str = "O2",
    asan: bool = False,
    asan_correctness: bool = False,
) -> bool:
    base = spec.c.binary
    cwd = Path(spec.c.cwd)
    if asan_correctness:
        return (cwd / f"{base}_asan_correctness").exists()
    if asan:
        return (cwd / f"{base}_{opt_level}_asan").exists()
    # Prefer the explicit opt-level binary when present (works for any opt level
    # including O2 with the new naming scheme); fall back to legacy names only
    # if the explicit binary is missing.
    explicit = cwd / f"{base}_{opt_level}_{allocator}"
    if explicit.exists():
        return True
    if opt_level == "O2" and allocator == "glibc":
        return (cwd / base).exists()
    if opt_level == "O2":
        return (cwd / f"{base}_{allocator}").exists()
    return False


def _oracle_csv_exists(spec: BenchmarkSpec, size: str) -> bool:
    if not spec.java.oracle_csv:
        return False
    p = Path(spec.java.oracle_csv.replace("{size}", size))
    return p.exists()


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="perf_harness — perf-stat measurement driver")
    parser.add_argument("--registry", default="perf_harness/benchmarks.yaml")
    parser.add_argument("--size", default="small", choices=["small", "default", "large"])
    parser.add_argument("--trials", type=int, default=5)
    parser.add_argument("--keep-first", action="store_true")
    parser.add_argument("--benchmarks", default="", help="comma-separated names; empty = all in tag-filter")
    parser.add_argument("--tag-filter", default="core")
    parser.add_argument("--java-configs", default="g1,parallel,zgc,serial")
    parser.add_argument("--c-allocators", default="glibc,mimalloc,jemalloc")
    parser.add_argument("--opt-levels", default="O2",
                        help="comma-separated opt levels (e.g. O0,O1,O2,O3)")
    parser.add_argument("--with-asan", action="store_true",
                        help="add an ASan perf-axis variant per opt level")
    parser.add_argument("--asan-correctness-only", action="store_true",
                        help="run a single ASan correctness pass per benchmark; no perf-stat")
    parser.add_argument("--java-heap-sizes", default="",
                        help="comma-separated heap sizes to sweep (e.g. 32m,64m,128m,256m,512m,1g)")
    parser.add_argument("--java-iters", type=int, default=None,
                        help="override DaCapo -n N (warmup_iterations from YAML); use 1 for single-shot")
    parser.add_argument("--with-oracle-gc", action="store_true")
    parser.add_argument("--java-path", default=os.environ.get("JAVA_HOME", "/usr") + "/bin/java")
    parser.add_argument("--dacapo-jar", default="dacapo-23.11-MR2-chopin.jar")
    parser.add_argument("--oracle-runner", default="../run_oracle_gc.sh")
    parser.add_argument("--cpu", type=int, default=0, help="CPU for native entries with c.pin_cpu=true")
    parser.add_argument("--rss-interval-ms", type=int, default=20)
    parser.add_argument("--output-dir", default=None)
    parser.add_argument("--dry-run", action="store_true")
    return parser


def _run(args: argparse.Namespace) -> int:
    specs = load_registry(args.registry)
    specs = filter_by_tag(specs, args.tag_filter)
    if args.benchmarks:
        wanted = set(args.benchmarks.split(","))
        specs = [s for s in specs if s.name in wanted]
    if not specs:
        print("No benchmarks selected", file=sys.stderr)
        return 1

    ctx = BuildContext(
        java_path=args.java_path,
        dacapo_jar=args.dacapo_jar,
        oracle_runner=args.oracle_runner,
    )

    out_dir = Path(args.output_dir) if args.output_dir else Path(
        f"perf_harness/results/{dt.datetime.utcnow():%Y%m%dT%H%M%SZ}"
    )
    if not args.dry_run:
        out_dir.mkdir(parents=True, exist_ok=True)
        write_run_info(out_dir, args)

    perf_prefix = _build_perf_prefix()
    pin_prefix = _build_pin_prefix(args.cpu)
    if args.asan_correctness_only:
        perf_prefix = []                   # ASan output goes to stderr, not perf-stat
        args.trials = 1
        args.keep_first = True
    if not args.dry_run and not perf_prefix and not args.asan_correctness_only:
        print("WARNING: perf not found in PATH; HW counters will be missing", file=sys.stderr)

    raw_path = out_dir / "raw.jsonl"
    failures_path = out_dir / "failures.log"

    total_runs = 0
    written_runs = 0

    raw_fp = None if args.dry_run else raw_path.open("w")
    failures_fp = None if args.dry_run else failures_path.open("w")

    try:
        for spec in specs:
            for config_label, lang in _enumerate_configs(spec, args):
                try:
                    if lang == "c":
                        label = config_label.removeprefix("c-")
                        if label == "asan-correctness":
                            opt = "O1"; alloc = "glibc"; asan = True; correctness = True
                        elif label.endswith("-asan"):
                            opt = label[: -len("-asan")]
                            alloc = "glibc"; asan = True; correctness = False
                        elif "-" in label:                       # "O3-mimalloc" form
                            opt, alloc = label.split("-", 1)
                            asan = False; correctness = False
                        else:                                     # legacy "glibc"/"mimalloc"
                            opt = "O2"; alloc = label
                            asan = False; correctness = False
                        if not _binary_exists(spec, allocator=alloc, opt_level=opt,
                                              asan=asan, asan_correctness=correctness):
                            msg = f"SKIP {spec.name}/{config_label}: binary missing"
                            print(msg, file=sys.stderr)
                            if failures_fp: failures_fp.write(msg + "\n")
                            continue
                        explicit_opt_binary = "-" in label and not asan and not correctness
                        cmd = build_c_command(spec, allocator=alloc, size=args.size,
                                              opt_level=opt, asan=asan,
                                              asan_correctness=correctness,
                                              explicit_opt_binary=explicit_opt_binary)
                    elif lang == "java":
                        # config_label is "java-g1" or "java-g1-Xmx64m"
                        parts = config_label.removeprefix("java-")
                        if "-Xmx" in parts:
                            gc, heap_tag = parts.split("-Xmx", 1)
                            heap_size = heap_tag  # e.g. "64m"
                        else:
                            gc = parts
                            heap_size = None
                        cmd = build_java_command(spec, gc=gc, size=args.size, ctx=ctx,
                                                 heap_size=heap_size,
                                                 iter_override=args.java_iters)
                    else:  # oracle
                        if not _oracle_csv_exists(spec, args.size):
                            msg = f"SKIP {spec.name}/oracle-gc: oracle.csv missing"
                            print(msg, file=sys.stderr)
                            if failures_fp: failures_fp.write(msg + "\n")
                            continue
                        cmd = build_oracle_gc_command(spec, size=args.size, ctx=ctx)
                except ValueError as e:
                    msg = f"SKIP {spec.name}/{config_label}: {e}"
                    print(msg, file=sys.stderr)
                    if failures_fp: failures_fp.write(msg + "\n")
                    continue

                expected = _expected_seconds(spec, "c" if lang == "c" else "java", args.size)
                timeout = max(30, expected * 10)

                if args.dry_run:
                    dry_pin = pin_prefix if lang == "c" and spec.c.pin_cpu else []
                    print(f"DRY {spec.name}/{config_label}: {' '.join(perf_prefix + ['-o', '<tmp>', '--'] + dry_pin + cmd.argv)}")
                    print(f"    cwd={cmd.cwd}  trials={args.trials}  timeout={timeout}s")
                    continue

                print(f"RUN {spec.name}/{config_label} (×{args.trials} trials, timeout={timeout}s)", file=sys.stderr)

                # Warm page cache for Java benchmarks that read large data from disk
                if lang in ("java", "oracle") and spec.java.cache_warmup:
                    print(f"  warming page cache: {spec.java.cache_warmup}", file=sys.stderr)
                    _warm_page_cache(spec.java.cache_warmup, Path("."))

                # CPU affinity is opt-in per native benchmark. Java stays
                # unpinned so DaCapo worker pools and GC/JIT helper threads
                # can use the host normally.
                effective_pin = pin_prefix if lang == "c" and spec.c.pin_cpu else []

                def do_one(_cmd=cmd, _to=timeout, _pin=effective_pin):
                    return run_one(
                        argv=_cmd.argv,
                        cwd=_cmd.cwd,
                        perf_prefix=perf_prefix,
                        cpu_pin_prefix=_pin,
                        timeout_seconds=_to,
                        rss_interval_ms=args.rss_interval_ms,
                    )

                trials = run_trials(do_one, n_trials=args.trials, keep_first=args.keep_first)

                for trial_idx, result in enumerate(trials):
                    if lang == "java" and result.status == "ok" and has_hidden_java_failure({
                        "lang": "java",
                        "config": config_label,
                        "stdout_tail": result.stdout_tail,
                        "stderr_tail": result.stderr_tail,
                        "status": result.status,
                    }):
                        result.status = "crashed"
                        result.stderr_tail = (
                            result.stderr_tail
                            + "\n[perf_harness] Java output contained DaCapo failure/OOME marker; "
                            "classifying run as crashed."
                        )[-2048:]

                    total_runs += 1
                    record = {
                        "benchmark": spec.name,
                        "config": config_label,
                        "lang": lang,
                        "size": args.size,
                        "trial": trial_idx,
                        **result.to_jsonable(),
                    }
                    raw_fp.write(json.dumps(record) + "\n")
                    raw_fp.flush()
                    written_runs += 1
                    if result.status != "ok":
                        failures_fp.write(
                            f"{spec.name}/{config_label} trial={trial_idx} status={result.status} "
                            f"exit={result.exit_code}\n{result.stderr_tail[-500:]}\n---\n"
                        )
                        failures_fp.flush()
    finally:
        if raw_fp: raw_fp.close()
        if failures_fp: failures_fp.close()

    print(f"\nDone. Wrote {written_runs}/{total_runs} runs to {raw_path}", file=sys.stderr)
    return 0


def main_with_argv(argv: list[str] | None = None) -> int:
    parser = _build_parser()
    args = parser.parse_args(argv)
    return _run(args)


def main() -> int:
    return main_with_argv(None)


if __name__ == "__main__":
    sys.exit(main())
