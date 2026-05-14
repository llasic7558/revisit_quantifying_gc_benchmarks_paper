"""Construct argv lists for C and Java benchmark runs. Pure functions, no I/O."""
from __future__ import annotations

from dataclasses import dataclass

from perf_harness.registry import BenchmarkSpec


GC_FLAGS = {
    "g1": "-XX:+UseG1GC",
    "parallel": "-XX:+UseParallelGC",
    "zgc": "-XX:+UseZGC",
    "serial": "-XX:+UseSerialGC",
}


@dataclass(frozen=True)
class BuildContext:
    java_path: str
    dacapo_jar: str
    oracle_runner: str


@dataclass
class Command:
    argv: list[str]
    cwd: str  # relative to benchmarks/


def _subst(args: list[str], size: str) -> list[str]:
    return [a.replace("{size}", size) for a in args]


def build_c_command(
    spec: BenchmarkSpec,
    allocator: str,
    size: str,
    opt_level: str = "O2",
    asan: bool = False,
    asan_correctness: bool = False,
    explicit_opt_binary: bool = False,
) -> Command:
    if allocator not in spec.c.allocator_variants:
        raise ValueError(
            f"allocator {allocator!r} not declared for {spec.name}; "
            f"have {spec.c.allocator_variants}"
        )
    if opt_level not in spec.c.opt_levels:
        raise ValueError(
            f"opt_level {opt_level!r} not declared for {spec.name}; "
            f"have {spec.c.opt_levels}"
        )
    base = spec.c.binary  # e.g. "./lusearch"
    if asan_correctness:
        binary = f"{base}_asan_correctness"
    elif asan:
        binary = f"{base}_{opt_level}_asan"
    elif explicit_opt_binary:
        binary = f"{base}_{opt_level}_{allocator}"
    elif opt_level == "O2" and allocator == "glibc":
        binary = base                              # back-compat: existing default
    elif opt_level == "O2":
        binary = f"{base}_{allocator}"             # back-compat: existing alloc variants
    else:
        binary = f"{base}_{opt_level}_{allocator}"
    return Command(
        argv=[binary, *_subst(spec.c.args, size)],
        cwd=spec.c.cwd,
    )


def build_java_command(
    spec: BenchmarkSpec, gc: str, size: str, ctx: BuildContext,
    heap_size: str | None = None,
    iter_override: int | None = None,
) -> Command:
    if gc not in GC_FLAGS:
        raise ValueError(f"unknown gc {gc!r}; have {list(GC_FLAGS)}")
    if iter_override is not None:
        n = iter_override
    else:
        if size not in spec.java.warmup_iterations:
            raise ValueError(f"no warmup_iterations declared for size={size}")
        n = spec.java.warmup_iterations[size]
    jvm_flags: list[str] = [GC_FLAGS[gc]]
    if heap_size:
        jvm_flags += [f"-Xms{heap_size}", f"-Xmx{heap_size}"]
    elif spec.java.heap_size and size in spec.java.heap_size:
        hs = spec.java.heap_size[size]
        jvm_flags += [f"-Xms{hs}", f"-Xmx{hs}"]
    if spec.java.jvm_args:
        jvm_flags += spec.java.jvm_args
    extra = list(spec.java.dacapo_args) if spec.java.dacapo_args else []
    return Command(
        argv=[
            ctx.java_path,
            *jvm_flags,
            "-jar",
            ctx.dacapo_jar,
            "-s",
            size,
            "-n",
            str(n),
            "--no-validation",
            *extra,
            spec.java.dacapo_name,
        ],
        cwd=".",
    )


def build_oracle_gc_command(
    spec: BenchmarkSpec, size: str, ctx: BuildContext
) -> Command:
    if not spec.java.oracle_csv:
        raise ValueError(f"no oracle_csv declared for {spec.name}")
    if size not in spec.java.expected_seconds:
        raise ValueError(
            f"size {size!r} not declared in expected_seconds for {spec.name}"
        )
    oracle = spec.java.oracle_csv.replace("{size}", size)
    return Command(
        argv=[
            ctx.oracle_runner,
            oracle,
            "-jar",
            ctx.dacapo_jar,
            "-s",
            size,
            "-n",
            "1",  # interpreter mode: no warmup
            spec.java.dacapo_name,
        ],
        cwd=".",
    )
