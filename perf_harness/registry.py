"""Benchmark registry: YAML → typed BenchmarkSpec records."""
from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path

import yaml


@dataclass
class CSpec:
    cwd: str
    binary: str
    args: list[str]
    allocator_variants: list[str]
    expected_seconds: dict[str, int]
    opt_levels: list[str] = field(default_factory=lambda: ["O2"])
    asan: bool = False
    pin_cpu: bool = False


@dataclass
class JavaSpec:
    dacapo_name: str
    warmup_iterations: dict[str, int]
    expected_seconds: dict[str, int]
    oracle_csv: str | None = None
    jvm_args: list[str] | None = None
    heap_size: dict[str, str] | None = None
    cache_warmup: list[str] | None = None
    # Extra args appended to the DaCapo invocation (after the benchmark name).
    # Used to force `-t 1` on benchmarks whose DaCapo cnf declares
    # `thread-model per_cpu` so the wallclock comparison stays apples-to-apples
    # with the single-threaded C baseline.
    dacapo_args: list[str] | None = None


@dataclass
class BenchmarkSpec:
    name: str
    tags: list[str]
    description: str
    c: CSpec
    java: JavaSpec | None


def load_registry(path: Path) -> list[BenchmarkSpec]:
    """Load and validate benchmarks.yaml."""
    text = Path(path).read_text()
    entries = yaml.safe_load(text)
    if not entries:
        raise ValueError(f"Registry {path} is empty")
    if not isinstance(entries, list):
        raise ValueError(f"Registry {path} must be a YAML list")

    specs: list[BenchmarkSpec] = []
    for i, entry in enumerate(entries):
        try:
            specs.append(_parse_entry(entry))
        except (KeyError, TypeError) as e:
            name = entry.get("name", f"<entry {i}>") if isinstance(entry, dict) else f"<entry {i}>"
            raise ValueError(f"Invalid registry entry '{name}': {e}") from e
    return specs


def _parse_entry(entry: dict) -> BenchmarkSpec:
    c_raw = entry["c"]
    j_raw = entry.get("java")
    java_spec = None
    if j_raw:
        java_spec = JavaSpec(
            dacapo_name=j_raw["dacapo_name"],
            warmup_iterations=dict(j_raw["warmup_iterations"]),
            expected_seconds=dict(j_raw.get("expected_seconds", {})),
            oracle_csv=j_raw.get("oracle_csv"),
            jvm_args=list(j_raw["jvm_args"]) if "jvm_args" in j_raw else None,
            heap_size=dict(j_raw["heap_size"]) if "heap_size" in j_raw else None,
            cache_warmup=list(j_raw["cache_warmup"]) if "cache_warmup" in j_raw else None,
            dacapo_args=list(j_raw["dacapo_args"]) if "dacapo_args" in j_raw else None,
        )
    return BenchmarkSpec(
        name=entry["name"],
        tags=list(entry.get("tags", [])),
        description=entry.get("description", ""),
        c=CSpec(
            cwd=c_raw["cwd"],
            binary=c_raw["binary"],
            args=list(c_raw["args"]),
            allocator_variants=list(c_raw.get("allocator_variants", ["glibc"])),
            expected_seconds=dict(c_raw.get("expected_seconds", {})),
            opt_levels=list(c_raw.get("opt_levels", ["O2"])),
            asan=bool(c_raw.get("asan", False)),
            pin_cpu=bool(c_raw.get("pin_cpu", False)),
        ),
        java=java_spec,
    )


def filter_by_tag(specs: list[BenchmarkSpec], tag: str) -> list[BenchmarkSpec]:
    return [s for s in specs if tag in s.tags]
