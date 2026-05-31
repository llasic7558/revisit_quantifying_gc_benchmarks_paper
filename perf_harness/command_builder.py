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


@dataclass(frozen=True)
class CCommandOptions:
    allocator: str = "glibc"
    opt_level: str = "O2"
    asan: bool = False
    asan_correctness: bool = False
    explicit_opt_binary: bool = False


def _subst(args: list[str], size: str) -> list[str]:
    return [a.replace("{size}", size) for a in args]


def parse_c_config_label(config_label: str) -> CCommandOptions:
    """Translate a harness config label into C binary selection options."""
    label = config_label.removeprefix("c-")
    if label == "asan-correctness":
        return CCommandOptions(asan=True, asan_correctness=True, opt_level="O1")
    if label.endswith("-asan"):
        return CCommandOptions(asan=True, opt_level=label[: -len("-asan")])
    if "-" in label:
        opt_level, allocator = label.split("-", 1)
        return CCommandOptions(
            allocator=allocator,
            opt_level=opt_level,
            explicit_opt_binary=True,
        )
    return CCommandOptions(allocator=label)


def c_binary_name(spec: BenchmarkSpec, options: CCommandOptions) -> str:
    base = spec.c.binary
    if options.asan_correctness:
        return f"{base}_asan_correctness"
    if options.asan:
        return f"{base}_{options.opt_level}_asan"
    if options.explicit_opt_binary:
        return f"{base}_{options.opt_level}_{options.allocator}"
    if options.opt_level == "O2" and options.allocator == "glibc":
        return base  # back-compat: existing default
    if options.opt_level == "O2":
        return f"{base}_{options.allocator}"  # back-compat: existing alloc variants
    return f"{base}_{options.opt_level}_{options.allocator}"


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
    binary = c_binary_name(
        spec,
        CCommandOptions(
            allocator=allocator,
            opt_level=opt_level,
            asan=asan,
            asan_correctness=asan_correctness,
            explicit_opt_binary=explicit_opt_binary,
        ),
    )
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
