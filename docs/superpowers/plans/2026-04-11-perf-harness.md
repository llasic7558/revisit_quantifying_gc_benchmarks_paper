# perf_harness Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a Linux performance measurement harness under `benchmarks/perf_harness/` that runs the core 7 C ports and the matching Java DaCapo benchmarks under `perf stat`, captures wall time / HW counters / cache behavior / peak RSS / RSS-over-time, and produces a JSONL+CSV+plots results bundle for the Hertz & Berger replication.

**Architecture:** Pure-Python orchestrator (no C, no JNI). Pure functions for parsing (perf-stat CSV, DaCapo stderr) live in their own modules with fixture-driven unit tests. The subprocess runner takes its `perf` prefix and `taskset` prefix as injected argv lists so the runner is testable on macOS with empty prefixes. Statistics (median + MAD, drop-first) are also pure functions. The CLI driver (`run_harness.py`) is a thin loop that walks the benchmark registry, dispatches trials, flushes JSONL after every run, and never holds in-memory state across benchmarks (so a SIGINT preserves all completed data).

**Tech Stack:**
- Python 3.10+ (`dataclasses`, `pathlib`, type hints)
- `pyyaml` for the benchmark registry
- `matplotlib` + `numpy` for aggregation and plots
- `pytest` for unit tests (mac-runnable)
- Linux runtime: `perf`, `/proc/<pid>/status`, `taskset`, optionally `schedtool`
- Git for commits between tasks

**Spec:** [`docs/superpowers/specs/2026-04-11-perf-harness-design.md`](../specs/2026-04-11-perf-harness-design.md)

---

## File Structure

Files created by this plan, all under `benchmarks/perf_harness/`:

```
perf_harness/
├── benchmarks.yaml              # core 7 benchmark registry (Task 2)
├── registry.py                  # YAML loader + BenchmarkSpec dataclass (Task 3)
├── command_builder.py           # BenchmarkSpec + config → argv list + cwd (Task 4)
├── perf_parser.py               # `perf stat -x,` CSV → metric dict (Task 5)
├── dacapo_parser.py             # DaCapo stderr → iteration-N ms (Task 6)
├── rss_poller.py                # /proc/<pid>/status sampler thread (Task 7)
├── runner.py                    # subprocess + timeout + perf + poller composition (Task 8)
├── trial_loop.py                # N trials, drop-first, RunResult list (Task 9)
├── run_harness.py               # CLI entry point + orchestration loop (Task 10)
├── aggregate.py                 # raw.jsonl → summary.csv (Task 11)
├── plots.py                     # matplotlib bar + line plots (Task 12)
├── README.md                    # usage, host setup, example outputs (Task 13)
└── tests/
    ├── __init__.py
    ├── conftest.py
    ├── fixtures/
    │   ├── benchmarks_test.yaml
    │   ├── sample_perf_csv.txt
    │   ├── sample_perf_csv_with_unsupported.txt
    │   ├── sample_dacapo_stderr.txt
    │   └── sample_raw.jsonl
    ├── test_registry.py
    ├── test_command_builder.py
    ├── test_perf_parser.py
    ├── test_dacapo_parser.py
    ├── test_rss_poller.py
    ├── test_runner.py            # uses injected empty prefixes — runs on macOS
    ├── test_trial_loop.py
    └── test_aggregate.py
```

**Boundaries:**
- `registry.py`, `command_builder.py`, `perf_parser.py`, `dacapo_parser.py` are **pure** (no I/O except file read in registry). Trivially testable.
- `rss_poller.py` takes an injected `read_status` callable so tests pass a fake `/proc` reader.
- `runner.py` takes injected `perf_prefix` and `cpu_pin_prefix` argv lists so macOS tests pass `[]` for both.
- `trial_loop.py` takes an injected `run_one_callable` so tests pass a stub that returns canned results.
- `run_harness.py` is the only module that wires real `perf` / `taskset` together. It has no unit tests; it is exercised end-to-end by the Task 14 smoke test on the Linux host.
- `aggregate.py` and `plots.py` consume only JSONL on disk, so they're testable from fixtures.

---

## Task 1: Bootstrap directory and test scaffolding

**Files:**
- Create: `perf_harness/__init__.py`
- Create: `perf_harness/tests/__init__.py`
- Create: `perf_harness/tests/conftest.py`
- Create: `perf_harness/tests/fixtures/.gitkeep`
- Create: `perf_harness/results/.gitkeep`

- [ ] **Step 1: Create directory structure**

```bash
mkdir -p perf_harness/tests/fixtures perf_harness/results
touch perf_harness/__init__.py perf_harness/tests/__init__.py
touch perf_harness/tests/fixtures/.gitkeep perf_harness/results/.gitkeep
```

- [ ] **Step 2: Write conftest.py with fixtures path helper**

`perf_harness/tests/conftest.py`:
```python
"""Shared pytest fixtures for perf_harness tests."""
from pathlib import Path
import pytest


FIXTURES_DIR = Path(__file__).parent / "fixtures"


@pytest.fixture
def fixtures_dir() -> Path:
    return FIXTURES_DIR


@pytest.fixture
def fixture_text():
    def _read(name: str) -> str:
        return (FIXTURES_DIR / name).read_text()
    return _read
```

- [ ] **Step 3: Verify pytest discovers the empty test directory**

Run: `cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks && python3 -m pytest perf_harness/tests/ -v`
Expected: `no tests ran` (exit 5) — confirms pytest can find the directory and import conftest without errors.

- [ ] **Step 4: Add a .gitignore for results/**

Append to `perf_harness/.gitignore`:
```
results/*
!results/.gitkeep
__pycache__/
*.pyc
```

- [ ] **Step 5: Commit**

```bash
git add perf_harness/__init__.py perf_harness/tests/__init__.py \
        perf_harness/tests/conftest.py perf_harness/tests/fixtures/.gitkeep \
        perf_harness/results/.gitkeep perf_harness/.gitignore
git commit -m "feat(perf_harness): bootstrap directory + test scaffolding"
```

---

## Task 2: Write benchmarks.yaml registry for the core 7

**Files:**
- Create: `perf_harness/benchmarks.yaml`
- Create: `perf_harness/tests/fixtures/benchmarks_test.yaml`

- [ ] **Step 1: Write the test fixture (smaller registry, used by registry tests)**

`perf_harness/tests/fixtures/benchmarks_test.yaml`:
```yaml
- name: lusearch
  tags: [core]
  description: "Lucene BM25 text search"
  c:
    cwd: c-lusearch
    binary: ./lusearch
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
  java:
    dacapo_name: lusearch
    warmup_iterations:
      small: 5
    expected_seconds:
      small: 5
    oracle_csv: "../oracles/lusearch_{size}_liveness.csv"

- name: sunflow
  tags: [core]
  description: "Whitted ray tracer"
  c:
    cwd: c-sunflow
    binary: ./sunflow
    args: ["-s", "{size}", "--output", "scratch/out.ppm"]
    allocator_variants: [glibc]
    expected_seconds:
      small: 1
  java:
    dacapo_name: sunflow
    warmup_iterations:
      small: 5
    expected_seconds:
      small: 10
```

- [ ] **Step 2: Write the production benchmarks.yaml with all 7 core benchmarks**

`perf_harness/benchmarks.yaml`:
```yaml
# Core benchmark registry for perf_harness.
# Add a new benchmark by appending an entry. Filter at runtime with --tag-filter.
# Path conventions: cwd is relative to benchmarks/ (the harness cwd).
# {size} is substituted at runtime from --size.

- name: luindex
  tags: [core]
  description: "Lucene text indexing — Wikipedia article corpus"
  c:
    cwd: c-luindex
    binary: ./luindex
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 30
      large: 300
  java:
    dacapo_name: luindex
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/luindex_{size}_liveness.csv"
    expected_seconds:
      small: 5
      default: 60
      large: 600

- name: lusearch
  tags: [core]
  description: "Lucene BM25 text search"
  c:
    cwd: c-lusearch
    binary: ./lusearch
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 30
      large: 300
  java:
    dacapo_name: lusearch
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/lusearch_{size}_liveness.csv"
    expected_seconds:
      small: 5
      default: 60
      large: 600

- name: sunflow
  tags: [core]
  description: "Whitted ray tracer (Cornell box, BVH)"
  c:
    cwd: c-sunflow
    binary: ./sunflow
    args: ["-s", "{size}", "--output", "scratch/out.ppm"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 1
      default: 5
      large: 60
  java:
    dacapo_name: sunflow
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/sunflow_{size}_liveness.csv"
    expected_seconds:
      small: 10
      default: 60
      large: 900

- name: xalan
  tags: [core]
  description: "XSLT transformation (XForms specs → HTML)"
  c:
    cwd: c-xalan
    binary: ./xalan
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 5
      default: 60
      large: 600
  java:
    dacapo_name: xalan
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/xalan_{size}_liveness.csv"
    expected_seconds:
      small: 10
      default: 120
      large: 1200

- name: h2
  tags: [core]
  description: "TPC-C in-memory database (B+ trees, 5 transaction types)"
  c:
    cwd: c-h2
    binary: ./h2
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 60
      large: 600
  java:
    dacapo_name: h2
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/h2_{size}_liveness.csv"
    expected_seconds:
      small: 10
      default: 120
      large: 1200

- name: zxing
  tags: [core]
  description: "Barcode decoder (Datamatrix, QR, EAN)"
  c:
    cwd: c-zxing
    binary: ./zxing
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 30
      large: 300
  java:
    dacapo_name: zxing
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/zxing_{size}_liveness.csv"
    expected_seconds:
      small: 5
      default: 60
      large: 600

- name: pmd
  tags: [core]
  description: "Java source analyzer (rule-based linter)"
  c:
    cwd: c-pmd
    binary: ./pmd
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 2
      default: 30
      large: 300
  java:
    dacapo_name: pmd
    warmup_iterations:
      small: 5
      default: 3
      large: 2
    oracle_csv: "../oracles/pmd_{size}_liveness.csv"
    expected_seconds:
      small: 5
      default: 60
      large: 600
```

- [ ] **Step 3: Verify YAML syntax**

Run: `python3 -c "import yaml; entries = yaml.safe_load(open('perf_harness/benchmarks.yaml')); assert len(entries) == 7; print(f'OK: {len(entries)} benchmarks')"`
Expected: `OK: 7 benchmarks`

- [ ] **Step 4: Verify the test fixture parses too**

Run: `python3 -c "import yaml; e = yaml.safe_load(open('perf_harness/tests/fixtures/benchmarks_test.yaml')); assert len(e) == 2; print('OK')"`
Expected: `OK`

- [ ] **Step 5: Commit**

```bash
git add perf_harness/benchmarks.yaml perf_harness/tests/fixtures/benchmarks_test.yaml
git commit -m "feat(perf_harness): benchmark registry for core 7 + test fixture"
```

---

## Task 3: registry.py — YAML loader and BenchmarkSpec dataclass

**Files:**
- Create: `perf_harness/registry.py`
- Create: `perf_harness/tests/test_registry.py`

- [ ] **Step 1: Write the failing tests**

`perf_harness/tests/test_registry.py`:
```python
"""Tests for the YAML benchmark registry loader."""
from pathlib import Path
import pytest

from perf_harness.registry import (
    BenchmarkSpec,
    CSpec,
    JavaSpec,
    load_registry,
    filter_by_tag,
)


def test_load_registry_returns_list_of_specs(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    assert len(specs) == 2
    assert all(isinstance(s, BenchmarkSpec) for s in specs)


def test_lusearch_spec_fields(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    assert lus.tags == ["core"]
    assert isinstance(lus.c, CSpec)
    assert lus.c.cwd == "c-lusearch"
    assert lus.c.binary == "./lusearch"
    assert lus.c.args == ["-s", "{size}"]
    assert lus.c.allocator_variants == ["glibc", "mimalloc", "jemalloc"]
    assert lus.c.expected_seconds == {"small": 2}
    assert isinstance(lus.java, JavaSpec)
    assert lus.java.dacapo_name == "lusearch"
    assert lus.java.warmup_iterations == {"small": 5}
    assert lus.java.oracle_csv == "../oracles/lusearch_{size}_liveness.csv"


def test_filter_by_tag_keeps_matching(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    core = filter_by_tag(specs, "core")
    assert len(core) == 2
    assert filter_by_tag(specs, "nonexistent") == []


def test_load_registry_rejects_missing_required_field(tmp_path: Path):
    bad = tmp_path / "bad.yaml"
    bad.write_text("- name: foo\n  tags: [core]\n")  # no c, no java
    with pytest.raises(ValueError, match="lusearch|foo"):
        load_registry(bad)


def test_load_registry_rejects_empty_file(tmp_path: Path):
    bad = tmp_path / "empty.yaml"
    bad.write_text("")
    with pytest.raises(ValueError, match="empty"):
        load_registry(bad)
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_registry.py -v`
Expected: `ImportError: cannot import name 'BenchmarkSpec' from 'perf_harness.registry'` — module doesn't exist yet.

- [ ] **Step 3: Implement registry.py**

`perf_harness/registry.py`:
```python
"""Benchmark registry: YAML → typed BenchmarkSpec records."""
from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

import yaml


@dataclass(frozen=True)
class CSpec:
    cwd: str
    binary: str
    args: list[str]
    allocator_variants: list[str]
    expected_seconds: dict[str, int]


@dataclass(frozen=True)
class JavaSpec:
    dacapo_name: str
    warmup_iterations: dict[str, int]
    expected_seconds: dict[str, int]
    oracle_csv: Optional[str] = None


@dataclass(frozen=True)
class BenchmarkSpec:
    name: str
    tags: list[str]
    description: str
    c: CSpec
    java: JavaSpec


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
    j_raw = entry["java"]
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
        ),
        java=JavaSpec(
            dacapo_name=j_raw["dacapo_name"],
            warmup_iterations=dict(j_raw["warmup_iterations"]),
            expected_seconds=dict(j_raw.get("expected_seconds", {})),
            oracle_csv=j_raw.get("oracle_csv"),
        ),
    )


def filter_by_tag(specs: list[BenchmarkSpec], tag: str) -> list[BenchmarkSpec]:
    return [s for s in specs if tag in s.tags]
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_registry.py -v`
Expected: 5 passed.

- [ ] **Step 5: Verify production benchmarks.yaml also loads cleanly**

Run: `cd benchmarks && python3 -c "from perf_harness.registry import load_registry; specs = load_registry('perf_harness/benchmarks.yaml'); print(f'OK: {len(specs)} specs:', [s.name for s in specs])"`
Expected: `OK: 7 specs: ['luindex', 'lusearch', 'sunflow', 'xalan', 'h2', 'zxing', 'pmd']`

- [ ] **Step 6: Commit**

```bash
git add perf_harness/registry.py perf_harness/tests/test_registry.py
git commit -m "feat(perf_harness): registry loader with BenchmarkSpec dataclass"
```

---

## Task 4: command_builder.py — argv list construction

**Files:**
- Create: `perf_harness/command_builder.py`
- Create: `perf_harness/tests/test_command_builder.py`

- [ ] **Step 1: Write the failing tests**

`perf_harness/tests/test_command_builder.py`:
```python
"""Tests for command construction (no subprocess execution)."""
from pathlib import Path

from perf_harness.registry import load_registry
from perf_harness.command_builder import (
    BuildContext,
    build_c_command,
    build_java_command,
    build_oracle_gc_command,
)


def _ctx(java_path="/usr/bin/java", dacapo_jar="dacapo.jar", oracle_runner="../run_oracle_gc.sh"):
    return BuildContext(
        java_path=java_path,
        dacapo_jar=dacapo_jar,
        oracle_runner=oracle_runner,
    )


def test_build_c_command_default_allocator(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    cmd = build_c_command(lus, allocator="glibc", size="small")
    assert cmd.argv == ["./lusearch", "-s", "small"]
    assert cmd.cwd == "c-lusearch"


def test_build_c_command_mimalloc_variant(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    cmd = build_c_command(lus, allocator="mimalloc", size="small")
    assert cmd.argv == ["./lusearch_mimalloc", "-s", "small"]


def test_build_c_command_substitutes_size(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    sun = next(s for s in specs if s.name == "sunflow")
    cmd = build_c_command(sun, allocator="glibc", size="small")
    assert "-s" in cmd.argv and "small" in cmd.argv
    assert "{size}" not in " ".join(cmd.argv)


def test_build_java_command_g1(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    cmd = build_java_command(lus, gc="g1", size="small", ctx=_ctx())
    assert cmd.argv[0] == "/usr/bin/java"
    assert "-XX:+UseG1GC" in cmd.argv
    assert "-jar" in cmd.argv
    assert "dacapo.jar" in cmd.argv
    assert "-n" in cmd.argv
    n_idx = cmd.argv.index("-n")
    assert cmd.argv[n_idx + 1] == "5"  # warmup_iterations.small
    assert "lusearch" in cmd.argv  # dacapo_name


def test_build_java_command_zgc(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    cmd = build_java_command(lus, gc="zgc", size="small", ctx=_ctx())
    assert "-XX:+UseZGC" in cmd.argv
    assert "-XX:+UseG1GC" not in cmd.argv


def test_build_java_command_unknown_gc_raises(fixtures_dir: Path):
    import pytest
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    with pytest.raises(ValueError, match="unknown gc"):
        build_java_command(lus, gc="cms", size="small", ctx=_ctx())


def test_build_oracle_gc_command(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    cmd = build_oracle_gc_command(lus, size="small", ctx=_ctx())
    assert cmd.argv[0] == "../run_oracle_gc.sh"
    assert "../oracles/lusearch_small_liveness.csv" in cmd.argv
    assert "-jar" in cmd.argv
    assert "-n" in cmd.argv
    n_idx = cmd.argv.index("-n")
    assert cmd.argv[n_idx + 1] == "1"  # interpreter mode forces -n 1
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_command_builder.py -v`
Expected: `ImportError: cannot import name 'BuildContext'`.

- [ ] **Step 3: Implement command_builder.py**

`perf_harness/command_builder.py`:
```python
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


@dataclass(frozen=True)
class Command:
    argv: list[str]
    cwd: str  # relative to benchmarks/


def _subst(args: list[str], size: str) -> list[str]:
    return [a.replace("{size}", size) for a in args]


def build_c_command(spec: BenchmarkSpec, allocator: str, size: str) -> Command:
    if allocator not in spec.c.allocator_variants:
        raise ValueError(
            f"allocator {allocator!r} not declared for {spec.name}; "
            f"have {spec.c.allocator_variants}"
        )
    binary = spec.c.binary if allocator == "glibc" else f"{spec.c.binary}_{allocator}"
    return Command(
        argv=[binary, *_subst(spec.c.args, size)],
        cwd=spec.c.cwd,
    )


def build_java_command(
    spec: BenchmarkSpec, gc: str, size: str, ctx: BuildContext
) -> Command:
    if gc not in GC_FLAGS:
        raise ValueError(f"unknown gc {gc!r}; have {list(GC_FLAGS)}")
    if size not in spec.java.warmup_iterations:
        raise ValueError(f"no warmup_iterations declared for size={size}")
    n = spec.java.warmup_iterations[size]
    return Command(
        argv=[
            ctx.java_path,
            GC_FLAGS[gc],
            "-jar",
            ctx.dacapo_jar,
            "-s",
            size,
            "-n",
            str(n),
            spec.java.dacapo_name,
        ],
        cwd=".",
    )


def build_oracle_gc_command(
    spec: BenchmarkSpec, size: str, ctx: BuildContext
) -> Command:
    if not spec.java.oracle_csv:
        raise ValueError(f"no oracle_csv declared for {spec.name}")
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
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_command_builder.py -v`
Expected: 7 passed.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/command_builder.py perf_harness/tests/test_command_builder.py
git commit -m "feat(perf_harness): command builder for C/Java/OracleGC argv lists"
```

---

## Task 5: perf_parser.py — parse `perf stat -x,` CSV output

**Files:**
- Create: `perf_harness/perf_parser.py`
- Create: `perf_harness/tests/fixtures/sample_perf_csv.txt`
- Create: `perf_harness/tests/fixtures/sample_perf_csv_with_unsupported.txt`
- Create: `perf_harness/tests/test_perf_parser.py`

- [ ] **Step 1: Create the fixture files**

`perf_harness/tests/fixtures/sample_perf_csv.txt`:
```
1234.56,msec,task-clock,1234560000,100.00,1.000,CPUs utilized
4500000000,,cycles,1234560000,100.00,3.645,GHz
3200000000,,instructions,1234560000,100.00,0.71,insn per cycle
85000000,,cache-references,1234560000,100.00,68.853,M/sec
4200000,,cache-misses,1234560000,100.00,4.94,% of all cache refs
12000,,page-faults,1234560000,100.00,9.720,/sec
45,,context-switches,1234560000,100.00,0.036,/sec
2,,cpu-migrations,1234560000,100.00,0.002,/sec
```

`perf_harness/tests/fixtures/sample_perf_csv_with_unsupported.txt`:
```
1000.00,msec,task-clock,1000000000,100.00,1.000,CPUs utilized
3000000000,,cycles,1000000000,100.00,3.000,GHz
<not supported>,,LLC-loads,0,0.00,,
<not counted>,,LLC-load-misses,0,0.00,,
500000,,branch-misses,500000000,50.00,,
```

- [ ] **Step 2: Write the failing tests**

`perf_harness/tests/test_perf_parser.py`:
```python
"""Tests for perf stat -x, CSV parser."""
from perf_harness.perf_parser import parse_perf_csv, PerfMetric


def test_parses_basic_csv(fixture_text):
    text = fixture_text("sample_perf_csv.txt")
    metrics = parse_perf_csv(text)
    assert "task-clock" in metrics
    assert "cycles" in metrics
    assert "cache-misses" in metrics
    assert metrics["task-clock"].value == 1234.56
    assert metrics["task-clock"].unit == "msec"
    assert metrics["cycles"].value == 4500000000
    assert metrics["cycles"].unit == ""


def test_task_clock_seconds_helper(fixture_text):
    from perf_harness.perf_parser import task_clock_seconds
    text = fixture_text("sample_perf_csv.txt")
    metrics = parse_perf_csv(text)
    assert task_clock_seconds(metrics) == 1.23456


def test_unsupported_and_not_counted_become_none(fixture_text):
    text = fixture_text("sample_perf_csv_with_unsupported.txt")
    metrics = parse_perf_csv(text)
    assert metrics["LLC-loads"].value is None
    assert metrics["LLC-load-misses"].value is None
    assert metrics["cycles"].value == 3000000000


def test_multiplexing_percentage_recorded(fixture_text):
    text = fixture_text("sample_perf_csv_with_unsupported.txt")
    metrics = parse_perf_csv(text)
    assert metrics["branch-misses"].pct_running == 50.0
    assert metrics["cycles"].pct_running == 100.0


def test_blank_lines_ignored():
    text = "\n1000,msec,task-clock,1000000000,100.00,1.000,CPUs utilized\n\n"
    metrics = parse_perf_csv(text)
    assert "task-clock" in metrics
    assert len(metrics) == 1


def test_metric_to_dict():
    m = PerfMetric(value=42, unit="", pct_running=100.0)
    d = m.to_dict()
    assert d == {"value": 42, "unit": "", "pct_running": 100.0}
```

- [ ] **Step 3: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_perf_parser.py -v`
Expected: `ImportError: cannot import name 'parse_perf_csv'`.

- [ ] **Step 4: Implement perf_parser.py**

`perf_harness/perf_parser.py`:
```python
"""Parse `perf stat -x,` machine-readable CSV output.

Format per perf-stat(1):
  <value>,<unit>,<event>,<run-time-ns>,<pct-running>,<derived>,<derived-unit>

Special values:
  <not supported>  — counter unavailable on this CPU
  <not counted>    — perf chose not to schedule this event (multiplexing failure)
"""
from __future__ import annotations

from dataclasses import dataclass
from typing import Optional


@dataclass(frozen=True)
class PerfMetric:
    value: Optional[float]  # None if <not supported> / <not counted>
    unit: str
    pct_running: float  # 0..100; <100 indicates multiplexing

    def to_dict(self) -> dict:
        return {
            "value": self.value,
            "unit": self.unit,
            "pct_running": self.pct_running,
        }


def parse_perf_csv(text: str) -> dict[str, PerfMetric]:
    metrics: dict[str, PerfMetric] = {}
    for line in text.splitlines():
        line = line.strip()
        if not line:
            continue
        cells = line.split(",")
        if len(cells) < 5:
            continue
        raw_value, unit, event, _runtime_ns, pct_str = cells[0], cells[1], cells[2], cells[3], cells[4]
        if raw_value in ("<not supported>", "<not counted>"):
            value: Optional[float] = None
        else:
            try:
                value = float(raw_value)
                if value.is_integer():
                    value = int(value)
            except ValueError:
                continue
        try:
            pct = float(pct_str) if pct_str else 0.0
        except ValueError:
            pct = 0.0
        metrics[event] = PerfMetric(value=value, unit=unit, pct_running=pct)
    return metrics


def task_clock_seconds(metrics: dict[str, PerfMetric]) -> Optional[float]:
    """Convert task-clock (msec) to seconds. None if missing."""
    m = metrics.get("task-clock")
    if m is None or m.value is None:
        return None
    return m.value / 1000.0
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_perf_parser.py -v`
Expected: 6 passed.

- [ ] **Step 6: Commit**

```bash
git add perf_harness/perf_parser.py perf_harness/tests/test_perf_parser.py \
        perf_harness/tests/fixtures/sample_perf_csv.txt \
        perf_harness/tests/fixtures/sample_perf_csv_with_unsupported.txt
git commit -m "feat(perf_harness): perf stat -x, CSV parser"
```

---

## Task 6: dacapo_parser.py — extract iteration time from DaCapo stderr

**Files:**
- Create: `perf_harness/dacapo_parser.py`
- Create: `perf_harness/tests/fixtures/sample_dacapo_stderr.txt`
- Create: `perf_harness/tests/test_dacapo_parser.py`

- [ ] **Step 1: Create the fixture (use real DaCapo banner format)**

`perf_harness/tests/fixtures/sample_dacapo_stderr.txt`:
```
Using scaled threading model. 8 processors detected, 8 threads used to drive the workload, in a possible range of [1,256]
===== DaCapo simple lusearch starting warmup 1 =====
===== DaCapo simple lusearch completed warmup 1 in 4321 msec =====
===== DaCapo simple lusearch starting warmup 2 =====
===== DaCapo simple lusearch completed warmup 2 in 1876 msec =====
===== DaCapo simple lusearch starting warmup 3 =====
===== DaCapo simple lusearch completed warmup 3 in 1654 msec =====
===== DaCapo simple lusearch starting warmup 4 =====
===== DaCapo simple lusearch completed warmup 4 in 1612 msec =====
===== DaCapo simple lusearch starting =====
===== DaCapo simple lusearch PASSED in 1598 msec =====
```

- [ ] **Step 2: Write the failing tests**

`perf_harness/tests/test_dacapo_parser.py`:
```python
"""Tests for DaCapo stderr parser."""
from perf_harness.dacapo_parser import parse_dacapo_stderr


def test_extracts_final_iteration_time(fixture_text):
    text = fixture_text("sample_dacapo_stderr.txt")
    result = parse_dacapo_stderr(text)
    assert result.final_msec == 1598
    assert result.passed is True


def test_extracts_warmup_iterations(fixture_text):
    text = fixture_text("sample_dacapo_stderr.txt")
    result = parse_dacapo_stderr(text)
    assert result.warmup_msec == [4321, 1876, 1654, 1612]


def test_failed_run_marked():
    text = "===== DaCapo simple foo FAILED in 999 msec =====\n"
    result = parse_dacapo_stderr(text)
    assert result.passed is False
    assert result.final_msec == 999


def test_no_dacapo_lines_returns_none():
    result = parse_dacapo_stderr("random output\nnothing here\n")
    assert result.final_msec is None
    assert result.passed is None
    assert result.warmup_msec == []
```

- [ ] **Step 3: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_dacapo_parser.py -v`
Expected: `ImportError: cannot import name 'parse_dacapo_stderr'`.

- [ ] **Step 4: Implement dacapo_parser.py**

`perf_harness/dacapo_parser.py`:
```python
"""Parse DaCapo Harness stderr lines for iteration timings."""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from typing import Optional


WARMUP_RE = re.compile(r"completed warmup \d+ in (\d+) msec")
FINAL_PASSED_RE = re.compile(r"PASSED in (\d+) msec")
FINAL_FAILED_RE = re.compile(r"FAILED in (\d+) msec")


@dataclass
class DacapoResult:
    warmup_msec: list[int] = field(default_factory=list)
    final_msec: Optional[int] = None
    passed: Optional[bool] = None  # None if no DaCapo banner found at all


def parse_dacapo_stderr(text: str) -> DacapoResult:
    result = DacapoResult()
    for line in text.splitlines():
        if m := WARMUP_RE.search(line):
            result.warmup_msec.append(int(m.group(1)))
            continue
        if m := FINAL_PASSED_RE.search(line):
            result.final_msec = int(m.group(1))
            result.passed = True
            continue
        if m := FINAL_FAILED_RE.search(line):
            result.final_msec = int(m.group(1))
            result.passed = False
    return result
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_dacapo_parser.py -v`
Expected: 4 passed.

- [ ] **Step 6: Commit**

```bash
git add perf_harness/dacapo_parser.py perf_harness/tests/test_dacapo_parser.py \
        perf_harness/tests/fixtures/sample_dacapo_stderr.txt
git commit -m "feat(perf_harness): DaCapo stderr parser for iteration times"
```

---

## Task 7: rss_poller.py — RSS sampler with downsampling

**Files:**
- Create: `perf_harness/rss_poller.py`
- Create: `perf_harness/tests/test_rss_poller.py`

- [ ] **Step 1: Write the failing tests**

`perf_harness/tests/test_rss_poller.py`:
```python
"""Tests for the RSS poller (with injected status reader for macOS portability)."""
import threading
import time

from perf_harness.rss_poller import RssPoller, downsample, parse_vmrss_kb


def test_parse_vmrss_kb():
    status = "Name:\tjava\nVmRSS:\t  131072 kB\nVmSize:\t 1234 kB\n"
    assert parse_vmrss_kb(status) == 131072


def test_parse_vmrss_kb_missing_returns_none():
    assert parse_vmrss_kb("Name:\tfoo\n") is None


def test_downsample_short_input_returns_unchanged():
    samples = [(i * 1000, i * 100) for i in range(10)]
    out = downsample(samples, max_points=100)
    assert out == samples


def test_downsample_decimates_to_max_points():
    samples = [(i * 1000, i * 100) for i in range(10000)]
    out = downsample(samples, max_points=100)
    assert len(out) == 100
    assert out[0] == samples[0]
    assert out[-1] == samples[-1]


def test_poller_collects_samples_with_fake_reader():
    """Poller uses an injected reader so we can simulate /proc on macOS."""
    rss_values = iter([1000, 2000, 3000, 4000, 5000])
    seen = []

    def fake_reader(pid: int) -> str:
        try:
            v = next(rss_values)
            seen.append(v)
            return f"VmRSS:\t {v} kB\n"
        except StopIteration:
            return ""  # process gone

    poller = RssPoller(pid=12345, interval_ms=5, read_status=fake_reader)
    poller.start()
    time.sleep(0.05)  # let it sample a few times
    poller.stop()
    samples = poller.samples()
    assert len(samples) >= 3
    rss_kb = [rss for _t, rss in samples]
    assert all(r in {1000, 2000, 3000, 4000, 5000} for r in rss_kb)


def test_poller_peak_rss():
    rss_values = iter([1000, 5000, 2000, 3000])

    def fake_reader(pid: int) -> str:
        try:
            v = next(rss_values)
            return f"VmRSS:\t {v} kB\n"
        except StopIteration:
            return ""

    poller = RssPoller(pid=1, interval_ms=2, read_status=fake_reader)
    poller.start()
    time.sleep(0.05)
    poller.stop()
    assert poller.peak_rss_kb() == 5000
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_rss_poller.py -v`
Expected: `ImportError`.

- [ ] **Step 3: Implement rss_poller.py**

`perf_harness/rss_poller.py`:
```python
"""Poll /proc/<pid>/status VmRSS in a background thread.

The reader is injected so the poller is testable on platforms without /proc.
"""
from __future__ import annotations

import re
import threading
import time
from typing import Callable, Optional


VMRSS_RE = re.compile(r"VmRSS:\s+(\d+)\s*kB")


def parse_vmrss_kb(status_text: str) -> Optional[int]:
    m = VMRSS_RE.search(status_text)
    return int(m.group(1)) if m else None


def _default_reader(pid: int) -> str:
    try:
        with open(f"/proc/{pid}/status") as f:
            return f.read()
    except (FileNotFoundError, ProcessLookupError, PermissionError):
        return ""


class RssPoller:
    def __init__(
        self,
        pid: int,
        interval_ms: int = 20,
        read_status: Callable[[int], str] = _default_reader,
    ):
        self._pid = pid
        self._interval = interval_ms / 1000.0
        self._read = read_status
        self._stop = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._samples: list[tuple[int, int]] = []  # (monotonic_ns, rss_kb)
        self._lock = threading.Lock()

    def start(self) -> None:
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def _run(self) -> None:
        while not self._stop.is_set():
            text = self._read(self._pid)
            if not text:
                # process gone or unreadable — stop polling
                break
            rss = parse_vmrss_kb(text)
            if rss is not None:
                with self._lock:
                    self._samples.append((time.monotonic_ns(), rss))
            self._stop.wait(self._interval)

    def stop(self) -> None:
        self._stop.set()
        if self._thread:
            self._thread.join(timeout=1.0)

    def samples(self) -> list[tuple[int, int]]:
        with self._lock:
            return list(self._samples)

    def peak_rss_kb(self) -> Optional[int]:
        with self._lock:
            return max((rss for _t, rss in self._samples), default=None)


def downsample(
    samples: list[tuple[int, int]], max_points: int = 100
) -> list[tuple[int, int]]:
    if len(samples) <= max_points:
        return list(samples)
    step = len(samples) / max_points
    out: list[tuple[int, int]] = []
    for i in range(max_points):
        idx = int(i * step)
        out.append(samples[idx])
    out[-1] = samples[-1]  # always include the last point
    return out
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_rss_poller.py -v`
Expected: 6 passed.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/rss_poller.py perf_harness/tests/test_rss_poller.py
git commit -m "feat(perf_harness): RSS poller with injectable /proc reader"
```

---

## Task 8: runner.py — subprocess + perf + RSS poller composition

**Files:**
- Create: `perf_harness/runner.py`
- Create: `perf_harness/tests/test_runner.py`

- [ ] **Step 1: Write the failing tests**

`perf_harness/tests/test_runner.py`:
```python
"""Tests for the subprocess runner.

Uses empty perf_prefix and cpu_pin_prefix so the test runs on macOS without
perf/taskset. The runner is responsible for subprocess management, RSS
polling, and timeout — not for the perf invocation itself.
"""
import sys
import tempfile
from pathlib import Path

from perf_harness.runner import run_one, RunResult


PYTHON = sys.executable


def test_run_one_captures_exit_code(tmp_path: Path):
    result = run_one(
        argv=[PYTHON, "-c", "import sys; sys.exit(0)"],
        cwd=str(tmp_path),
        perf_prefix=[],
        cpu_pin_prefix=[],
        timeout_seconds=5,
        rss_interval_ms=10,
        rss_read_status=lambda pid: "",  # no RSS samples
    )
    assert isinstance(result, RunResult)
    assert result.exit_code == 0
    assert result.status == "ok"


def test_run_one_captures_stderr_tail(tmp_path: Path):
    result = run_one(
        argv=[PYTHON, "-c", "import sys; sys.stderr.write('boom\\n'); sys.exit(2)"],
        cwd=str(tmp_path),
        perf_prefix=[],
        cpu_pin_prefix=[],
        timeout_seconds=5,
        rss_interval_ms=10,
        rss_read_status=lambda pid: "",
    )
    assert result.exit_code == 2
    assert result.status == "crashed"
    assert "boom" in result.stderr_tail


def test_run_one_timeout_kills_subprocess(tmp_path: Path):
    result = run_one(
        argv=[PYTHON, "-c", "import time; time.sleep(60)"],
        cwd=str(tmp_path),
        perf_prefix=[],
        cpu_pin_prefix=[],
        timeout_seconds=1,
        rss_interval_ms=10,
        rss_read_status=lambda pid: "",
    )
    assert result.status == "timeout"


def test_run_one_collects_rss_samples(tmp_path: Path):
    rss_iter = iter([1000, 2000, 3000, 4000, 5000, 5000, 5000])

    def reader(pid: int) -> str:
        try:
            return f"VmRSS:\t {next(rss_iter)} kB\n"
        except StopIteration:
            return ""

    result = run_one(
        argv=[PYTHON, "-c", "import time; time.sleep(0.1)"],
        cwd=str(tmp_path),
        perf_prefix=[],
        cpu_pin_prefix=[],
        timeout_seconds=5,
        rss_interval_ms=10,
        rss_read_status=reader,
    )
    assert result.exit_code == 0
    assert result.peak_rss_kb is not None and result.peak_rss_kb >= 1000
    assert len(result.rss_curve) >= 1


def test_run_one_records_command(tmp_path: Path):
    result = run_one(
        argv=[PYTHON, "-c", "pass"],
        cwd=str(tmp_path),
        perf_prefix=[],
        cpu_pin_prefix=[],
        timeout_seconds=5,
        rss_interval_ms=10,
        rss_read_status=lambda pid: "",
    )
    assert result.command == [PYTHON, "-c", "pass"]
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_runner.py -v`
Expected: `ImportError`.

- [ ] **Step 3: Implement runner.py**

`perf_harness/runner.py`:
```python
"""Run a benchmark subprocess with perf wrapping, taskset pinning, RSS polling, and timeout.

The perf and pin prefixes are injected so this module is testable without perf
or taskset (macOS unit tests pass empty lists).
"""
from __future__ import annotations

import os
import signal
import subprocess
import tempfile
import time
from dataclasses import dataclass, field
from pathlib import Path
from typing import Callable, Optional

from perf_harness.perf_parser import parse_perf_csv, task_clock_seconds, PerfMetric
from perf_harness.rss_poller import RssPoller, downsample, _default_reader


@dataclass
class RunResult:
    command: list[str]
    cwd: str
    exit_code: Optional[int]
    status: str  # "ok", "crashed", "timeout"
    wall_seconds: float
    perf_metrics: dict[str, PerfMetric] = field(default_factory=dict)
    perf_task_clock_seconds: Optional[float] = None
    peak_rss_kb: Optional[int] = None
    rss_curve: list[tuple[int, int]] = field(default_factory=list)
    stdout_tail: str = ""
    stderr_tail: str = ""
    perf_csv_raw: str = ""

    def to_jsonable(self) -> dict:
        return {
            "command": self.command,
            "cwd": self.cwd,
            "exit_code": self.exit_code,
            "status": self.status,
            "wall_seconds": self.wall_seconds,
            "perf_task_clock_seconds": self.perf_task_clock_seconds,
            "perf_metrics": {k: v.to_dict() for k, v in self.perf_metrics.items()},
            "peak_rss_kb": self.peak_rss_kb,
            "rss_curve": self.rss_curve,
            "stdout_tail": self.stdout_tail,
            "stderr_tail": self.stderr_tail,
        }


def run_one(
    argv: list[str],
    cwd: str,
    perf_prefix: list[str],
    cpu_pin_prefix: list[str],
    timeout_seconds: float,
    rss_interval_ms: int = 20,
    rss_read_status: Callable[[int], str] = _default_reader,
    rss_max_points: int = 100,
) -> RunResult:
    """Execute one benchmark run. Returns a RunResult regardless of success.

    perf_prefix: e.g. ["perf", "stat", "-x,", "-e", "cycles,instructions", "-o", "<tmpfile>"]
                 An empty list disables perf wrapping (used in unit tests and as fallback).
    cpu_pin_prefix: e.g. ["taskset", "-c", "0"]. Empty list disables pinning.
    """
    perf_csv_path: Optional[str] = None
    full_argv = list(perf_prefix)
    if perf_prefix:
        # If caller didn't already wire -o, add one.
        if "-o" not in perf_prefix:
            tmp = tempfile.NamedTemporaryFile(
                prefix="perfstat_", suffix=".csv", delete=False
            )
            tmp.close()
            perf_csv_path = tmp.name
            full_argv += ["-o", perf_csv_path, "--"]
        else:
            o_idx = perf_prefix.index("-o")
            perf_csv_path = perf_prefix[o_idx + 1]
            if "--" not in perf_prefix:
                full_argv += ["--"]
    full_argv += list(cpu_pin_prefix) + list(argv)

    start = time.monotonic()
    try:
        proc = subprocess.Popen(
            full_argv,
            cwd=cwd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
    except FileNotFoundError as e:
        return RunResult(
            command=full_argv,
            cwd=cwd,
            exit_code=None,
            status="crashed",
            wall_seconds=0.0,
            stderr_tail=f"FileNotFoundError: {e}",
        )

    poller = RssPoller(
        pid=proc.pid, interval_ms=rss_interval_ms, read_status=rss_read_status
    )
    poller.start()

    status = "ok"
    try:
        stdout, stderr = proc.communicate(timeout=timeout_seconds)
    except subprocess.TimeoutExpired:
        status = "timeout"
        proc.terminate()
        try:
            stdout, stderr = proc.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            stdout, stderr = proc.communicate()
    finally:
        poller.stop()

    wall = time.monotonic() - start
    exit_code = proc.returncode
    if status == "ok" and exit_code != 0:
        status = "crashed"

    perf_metrics: dict[str, PerfMetric] = {}
    perf_csv_raw = ""
    perf_task_clock = None
    if perf_csv_path:
        try:
            perf_csv_raw = Path(perf_csv_path).read_text()
            perf_metrics = parse_perf_csv(perf_csv_raw)
            perf_task_clock = task_clock_seconds(perf_metrics)
        except FileNotFoundError:
            pass
        finally:
            try:
                os.unlink(perf_csv_path)
            except FileNotFoundError:
                pass

    return RunResult(
        command=full_argv,
        cwd=cwd,
        exit_code=exit_code,
        status=status,
        wall_seconds=wall,
        perf_metrics=perf_metrics,
        perf_task_clock_seconds=perf_task_clock,
        peak_rss_kb=poller.peak_rss_kb(),
        rss_curve=downsample(poller.samples(), max_points=rss_max_points),
        stdout_tail=(stdout or "")[-2048:],
        stderr_tail=(stderr or "")[-2048:],
        perf_csv_raw=perf_csv_raw,
    )
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_runner.py -v`
Expected: 5 passed.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/runner.py perf_harness/tests/test_runner.py
git commit -m "feat(perf_harness): subprocess runner with perf/taskset/RSS composition"
```

---

## Task 9: trial_loop.py — multi-trial executor with drop-first

**Files:**
- Create: `perf_harness/trial_loop.py`
- Create: `perf_harness/tests/test_trial_loop.py`

- [ ] **Step 1: Write the failing tests**

`perf_harness/tests/test_trial_loop.py`:
```python
"""Tests for the multi-trial executor."""
from perf_harness.runner import RunResult
from perf_harness.trial_loop import run_trials, median_mad


def _ok_result(wall: float) -> RunResult:
    return RunResult(
        command=["x"], cwd=".", exit_code=0, status="ok", wall_seconds=wall
    )


def test_run_trials_collects_all_results():
    results = run_trials(
        run_one=lambda: _ok_result(1.0),
        n_trials=5,
        keep_first=False,
    )
    assert len(results) == 5


def test_run_trials_marks_dropped_first():
    """The first trial is the cold-cache outlier — flagged but kept in JSONL."""
    counter = iter([10.0, 1.0, 1.0, 1.0, 1.0])
    results = run_trials(
        run_one=lambda: _ok_result(next(counter)),
        n_trials=5,
        keep_first=False,
    )
    assert results[0].dropped is True
    assert all(r.dropped is False for r in results[1:])


def test_keep_first_disables_drop():
    counter = iter([10.0, 1.0, 1.0])
    results = run_trials(
        run_one=lambda: _ok_result(next(counter)),
        n_trials=3,
        keep_first=True,
    )
    assert all(r.dropped is False for r in results)


def test_n_trials_one_keeps_the_only_trial():
    results = run_trials(
        run_one=lambda: _ok_result(1.0),
        n_trials=1,
        keep_first=False,
    )
    assert len(results) == 1
    assert results[0].dropped is False


def test_median_mad_basic():
    med, mad = median_mad([1.0, 2.0, 3.0, 4.0, 5.0])
    assert med == 3.0
    assert mad == 1.0


def test_median_mad_handles_none_values():
    med, mad = median_mad([1.0, None, 3.0, None, 5.0])
    assert med == 3.0
    assert mad == 2.0


def test_median_mad_all_none_returns_none():
    med, mad = median_mad([None, None])
    assert med is None and mad is None


def test_run_trials_continues_on_crash():
    """A crashed trial doesn't stop the rest."""
    sequence = [
        _ok_result(1.0),
        RunResult(command=["x"], cwd=".", exit_code=1, status="crashed", wall_seconds=0.5),
        _ok_result(1.0),
    ]
    iterator = iter(sequence)
    results = run_trials(
        run_one=lambda: next(iterator),
        n_trials=3,
        keep_first=True,
    )
    assert len(results) == 3
    assert results[1].status == "crashed"
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_trial_loop.py -v`
Expected: `ImportError` and dataclass field `dropped` missing.

- [ ] **Step 3: Add `dropped` field to RunResult**

Edit `perf_harness/runner.py`, in the `RunResult` dataclass add a new field after `command`/`cwd`:
```python
    dropped: bool = False
```
And in `to_jsonable`, add `"dropped": self.dropped,` to the dict.

- [ ] **Step 4: Implement trial_loop.py**

`perf_harness/trial_loop.py`:
```python
"""Run N trials of one (benchmark, config), drop trial 0 unless --keep-first."""
from __future__ import annotations

import statistics
from typing import Callable, Optional

from perf_harness.runner import RunResult


def run_trials(
    run_one: Callable[[], RunResult],
    n_trials: int,
    keep_first: bool,
) -> list[RunResult]:
    if n_trials < 1:
        raise ValueError(f"n_trials must be >= 1, got {n_trials}")
    results: list[RunResult] = []
    for i in range(n_trials):
        r = run_one()
        if i == 0 and n_trials > 1 and not keep_first:
            r.dropped = True
        results.append(r)
    return results


def median_mad(values: list[Optional[float]]) -> tuple[Optional[float], Optional[float]]:
    """Median and median-absolute-deviation, ignoring None entries."""
    clean = [v for v in values if v is not None]
    if not clean:
        return None, None
    med = statistics.median(clean)
    mad = statistics.median(abs(v - med) for v in clean)
    return med, mad
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_trial_loop.py perf_harness/tests/test_runner.py -v`
Expected: all pass (8 + 5).

- [ ] **Step 6: Commit**

```bash
git add perf_harness/trial_loop.py perf_harness/runner.py perf_harness/tests/test_trial_loop.py
git commit -m "feat(perf_harness): trial loop with drop-first + median/MAD stats"
```

---

## Task 10: run_harness.py — CLI driver

**Files:**
- Create: `perf_harness/run_harness.py`

This task has no unit tests — it is the wiring layer that composes all the unit-tested pieces. It will be exercised end-to-end by the Linux smoke test (Task 14). The plan still uses TDD-shaped steps for confidence: build it, run `--dry-run` on macOS to verify the matrix expansion, then commit.

- [ ] **Step 1: Write run_harness.py**

`perf_harness/run_harness.py`:
```python
#!/usr/bin/env python3
"""perf_harness — collect perf-stat + RSS metrics for C and Java DaCapo benchmarks.

Run from benchmarks/ on a Linux host:
    python3 -m perf_harness.run_harness --size small --trials 10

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
from dataclasses import asdict
from pathlib import Path
from typing import Optional

from perf_harness.command_builder import (
    BuildContext,
    Command,
    GC_FLAGS,
    build_c_command,
    build_java_command,
    build_oracle_gc_command,
)
from perf_harness.registry import BenchmarkSpec, filter_by_tag, load_registry
from perf_harness.runner import RunResult, run_one
from perf_harness.trial_loop import run_trials


PERF_EVENTS = ",".join([
    "task-clock",
    "cycles",
    "instructions",
    "cache-references",
    "cache-misses",
    "LLC-loads",
    "LLC-load-misses",
    "dTLB-load-misses",
    "iTLB-load-misses",
    "branch-instructions",
    "branch-misses",
    "page-faults",
    "minor-faults",
    "major-faults",
    "context-switches",
    "cpu-migrations",
])


def _build_perf_prefix() -> list[str]:
    if shutil.which("perf") is None:
        return []
    return ["perf", "stat", "-x,", "-e", PERF_EVENTS]


def _build_pin_prefix(cpu: int) -> list[str]:
    if shutil.which("taskset") is None:
        return []
    return ["taskset", "-c", str(cpu)]


def _git_sha(path: Path) -> Optional[str]:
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
    """Yield (config_label, lang) tuples for one benchmark."""
    configs: list[tuple[str, str]] = []
    for alloc in args.c_allocators.split(","):
        alloc = alloc.strip()
        if alloc and alloc in spec.c.allocator_variants:
            configs.append((f"c-{alloc}", "c"))
    for gc in args.java_configs.split(","):
        gc = gc.strip()
        if gc and gc in GC_FLAGS:
            configs.append((f"java-{gc}", "java"))
    if args.with_oracle_gc and spec.java.oracle_csv:
        configs.append(("java-oracle-gc", "oracle"))
    return configs


def _binary_exists(spec: BenchmarkSpec, allocator: str) -> bool:
    binary = spec.c.binary if allocator == "glibc" else f"{spec.c.binary}_{allocator}"
    return (Path(spec.c.cwd) / binary).exists()


def _oracle_csv_exists(spec: BenchmarkSpec, size: str) -> bool:
    if not spec.java.oracle_csv:
        return False
    p = Path(spec.java.oracle_csv.replace("{size}", size))
    return p.exists()


def main() -> int:
    parser = argparse.ArgumentParser(description="perf_harness — perf-stat measurement driver")
    parser.add_argument("--registry", default="perf_harness/benchmarks.yaml")
    parser.add_argument("--size", default="small", choices=["small", "default", "large"])
    parser.add_argument("--trials", type=int, default=10)
    parser.add_argument("--keep-first", action="store_true")
    parser.add_argument("--benchmarks", default="", help="comma-separated names; empty = all in tag-filter")
    parser.add_argument("--tag-filter", default="core")
    parser.add_argument("--java-configs", default="g1,parallel,zgc,serial")
    parser.add_argument("--c-allocators", default="glibc,mimalloc,jemalloc")
    parser.add_argument("--with-oracle-gc", action="store_true")
    parser.add_argument("--java-path", default=os.environ.get("JAVA_HOME", "/usr") + "/bin/java")
    parser.add_argument("--dacapo-jar", default="dacapo-23.11-MR2-chopin.jar")
    parser.add_argument("--oracle-runner", default="../run_oracle_gc.sh")
    parser.add_argument("--cpu", type=int, default=0, help="CPU to pin via taskset")
    parser.add_argument("--rss-interval-ms", type=int, default=20)
    parser.add_argument("--output-dir", default=None)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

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
    if not args.dry_run and not perf_prefix:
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
                # Build the command
                try:
                    if lang == "c":
                        alloc = config_label.removeprefix("c-")
                        if not _binary_exists(spec, alloc):
                            msg = f"SKIP {spec.name}/{config_label}: binary missing"
                            print(msg, file=sys.stderr)
                            if failures_fp: failures_fp.write(msg + "\n")
                            continue
                        cmd = build_c_command(spec, allocator=alloc, size=args.size)
                    elif lang == "java":
                        gc = config_label.removeprefix("java-")
                        cmd = build_java_command(spec, gc=gc, size=args.size, ctx=ctx)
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
                    print(f"DRY {spec.name}/{config_label}: {' '.join(perf_prefix + ['-o', '<tmp>', '--'] + pin_prefix + cmd.argv)}")
                    print(f"    cwd={cmd.cwd}  trials={args.trials}  timeout={timeout}s")
                    continue

                print(f"RUN {spec.name}/{config_label} (×{args.trials} trials, timeout={timeout}s)", file=sys.stderr)

                def do_one(_cmd=cmd, _to=timeout):
                    return run_one(
                        argv=_cmd.argv,
                        cwd=_cmd.cwd,
                        perf_prefix=perf_prefix,
                        cpu_pin_prefix=pin_prefix,
                        timeout_seconds=_to,
                        rss_interval_ms=args.rss_interval_ms,
                    )

                trials = run_trials(do_one, n_trials=args.trials, keep_first=args.keep_first)

                for trial_idx, result in enumerate(trials):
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


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Verify it imports cleanly**

Run: `cd benchmarks && python3 -c "from perf_harness import run_harness; print('OK')"`
Expected: `OK`

- [ ] **Step 3: Run --dry-run on macOS to verify matrix expansion**

Run: `cd benchmarks && python3 -m perf_harness.run_harness --dry-run --size small --benchmarks lusearch,sunflow --trials 3`
Expected: prints `DRY` lines for `lusearch/c-glibc`, `lusearch/c-mimalloc`, `lusearch/c-jemalloc`, `lusearch/java-g1`, `lusearch/java-parallel`, `lusearch/java-zgc`, `lusearch/java-serial`, and the same for sunflow. No errors.

- [ ] **Step 4: Run --dry-run with --with-oracle-gc to verify oracle skipping**

Run: `cd benchmarks && python3 -m perf_harness.run_harness --dry-run --size small --benchmarks lusearch --with-oracle-gc`
Expected: includes `lusearch/java-oracle-gc` in the dry-run output (the skip-if-missing check is gated on `not args.dry_run`, so dry-run shows the matrix as if everything existed).

- [ ] **Step 5: Run the full unit test suite to confirm nothing regressed**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/ -v`
Expected: all tests pass (totals across Tasks 3-9: registry 5, command_builder 7, perf_parser 6, dacapo_parser 4, rss_poller 6, runner 5, trial_loop 8 = 41 tests).

- [ ] **Step 6: Commit**

```bash
git add perf_harness/run_harness.py
git commit -m "feat(perf_harness): CLI driver with matrix expansion and JSONL streaming"
```

---

## Task 11: aggregate.py — JSONL → summary.csv

**Files:**
- Create: `perf_harness/aggregate.py`
- Create: `perf_harness/tests/fixtures/sample_raw.jsonl`
- Create: `perf_harness/tests/test_aggregate.py`

- [ ] **Step 1: Create the JSONL fixture**

`perf_harness/tests/fixtures/sample_raw.jsonl`:
```
{"benchmark":"lusearch","config":"c-glibc","lang":"c","size":"small","trial":0,"command":["./lusearch"],"cwd":"c-lusearch","exit_code":0,"status":"ok","wall_seconds":0.052,"perf_task_clock_seconds":0.051,"perf_metrics":{"cycles":{"value":150000000,"unit":"","pct_running":100.0},"cache-misses":{"value":40000,"unit":"","pct_running":100.0}},"peak_rss_kb":8200,"rss_curve":[[0,8000],[1000,8200]],"dropped":true}
{"benchmark":"lusearch","config":"c-glibc","lang":"c","size":"small","trial":1,"command":["./lusearch"],"cwd":"c-lusearch","exit_code":0,"status":"ok","wall_seconds":0.048,"perf_task_clock_seconds":0.047,"perf_metrics":{"cycles":{"value":140000000,"unit":"","pct_running":100.0},"cache-misses":{"value":38000,"unit":"","pct_running":100.0}},"peak_rss_kb":8100,"rss_curve":[[0,8000]],"dropped":false}
{"benchmark":"lusearch","config":"c-glibc","lang":"c","size":"small","trial":2,"command":["./lusearch"],"cwd":"c-lusearch","exit_code":0,"status":"ok","wall_seconds":0.050,"perf_task_clock_seconds":0.049,"perf_metrics":{"cycles":{"value":145000000,"unit":"","pct_running":100.0},"cache-misses":{"value":39000,"unit":"","pct_running":100.0}},"peak_rss_kb":8150,"rss_curve":[[0,8050]],"dropped":false}
{"benchmark":"lusearch","config":"java-g1","lang":"java","size":"small","trial":0,"command":["java"],"cwd":".","exit_code":0,"status":"ok","wall_seconds":4.500,"perf_task_clock_seconds":4.450,"perf_metrics":{"cycles":{"value":12000000000,"unit":"","pct_running":100.0},"cache-misses":{"value":2500000,"unit":"","pct_running":100.0}},"peak_rss_kb":410000,"rss_curve":[[0,200000],[100,410000]],"dropped":true}
{"benchmark":"lusearch","config":"java-g1","lang":"java","size":"small","trial":1,"command":["java"],"cwd":".","exit_code":0,"status":"ok","wall_seconds":3.800,"perf_task_clock_seconds":3.750,"perf_metrics":{"cycles":{"value":10000000000,"unit":"","pct_running":100.0},"cache-misses":{"value":2200000,"unit":"","pct_running":100.0}},"peak_rss_kb":400000,"rss_curve":[[0,200000],[100,400000]],"dropped":false}
```

- [ ] **Step 2: Write the failing tests**

`perf_harness/tests/test_aggregate.py`:
```python
"""Tests for the aggregator (JSONL → summary CSV)."""
import csv
from pathlib import Path

from perf_harness.aggregate import (
    load_jsonl,
    aggregate,
    write_summary_csv,
)


def test_load_jsonl(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    assert len(rows) == 5
    assert rows[0]["benchmark"] == "lusearch"


def test_aggregate_skips_dropped_trials(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    glibc = [r for r in summary if r["benchmark"] == "lusearch" and r["config"] == "c-glibc" and r["metric"] == "wall_seconds"][0]
    assert glibc["n_trials"] == 2  # trial 0 was dropped
    # median of 0.048, 0.050 = 0.049
    assert abs(glibc["median"] - 0.049) < 1e-6


def test_aggregate_extracts_perf_metric(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    cycles = [r for r in summary if r["benchmark"] == "lusearch" and r["config"] == "c-glibc" and r["metric"] == "perf.cycles"][0]
    assert cycles["n_trials"] == 2
    assert cycles["median"] == 142500000.0  # median of 140M, 145M


def test_aggregate_includes_peak_rss(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    rss = [r for r in summary if r["benchmark"] == "lusearch" and r["config"] == "c-glibc" and r["metric"] == "peak_rss_kb"][0]
    assert rss["median"] == 8125.0  # median of 8100, 8150


def test_write_summary_csv(fixtures_dir: Path, tmp_path: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    out = tmp_path / "summary.csv"
    write_summary_csv(summary, out)
    with open(out) as f:
        reader = csv.DictReader(f)
        rows_out = list(reader)
    assert len(rows_out) > 0
    assert "benchmark" in rows_out[0]
    assert "metric" in rows_out[0]
    assert "median" in rows_out[0]
    assert "mad" in rows_out[0]
```

- [ ] **Step 3: Run tests to verify they fail**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_aggregate.py -v`
Expected: `ImportError`.

- [ ] **Step 4: Implement aggregate.py**

`perf_harness/aggregate.py`:
```python
"""Aggregate raw.jsonl into long-format summary.csv with median + MAD."""
from __future__ import annotations

import csv
import json
import statistics
from collections import defaultdict
from pathlib import Path
from typing import Optional

from perf_harness.trial_loop import median_mad


def load_jsonl(path: Path) -> list[dict]:
    rows: list[dict] = []
    with open(path) as f:
        for line in f:
            line = line.strip()
            if line:
                rows.append(json.loads(line))
    return rows


def _extract_metrics(row: dict) -> dict[str, Optional[float]]:
    """Pull all numeric metrics out of one JSONL row, prefixing perf events with 'perf.'."""
    out: dict[str, Optional[float]] = {
        "wall_seconds": row.get("wall_seconds"),
        "perf_task_clock_seconds": row.get("perf_task_clock_seconds"),
        "peak_rss_kb": row.get("peak_rss_kb"),
    }
    perf = row.get("perf_metrics") or {}
    for event, m in perf.items():
        out[f"perf.{event}"] = m.get("value") if isinstance(m, dict) else None
    return out


def aggregate(rows: list[dict]) -> list[dict]:
    """Group by (benchmark, config, metric), compute median + MAD over non-dropped trials."""
    grouped: dict[tuple[str, str, str], list[Optional[float]]] = defaultdict(list)
    for row in rows:
        if row.get("dropped"):
            continue
        if row.get("status") != "ok":
            continue
        bench = row["benchmark"]
        config = row["config"]
        for metric, value in _extract_metrics(row).items():
            grouped[(bench, config, metric)].append(value)

    summary: list[dict] = []
    for (bench, config, metric), values in sorted(grouped.items()):
        med, mad = median_mad(values)
        clean = [v for v in values if v is not None]
        summary.append({
            "benchmark": bench,
            "config": config,
            "metric": metric,
            "n_trials": len(clean),
            "median": med,
            "mad": mad,
            "min": min(clean) if clean else None,
            "max": max(clean) if clean else None,
            "mean": statistics.mean(clean) if clean else None,
            "stdev": statistics.stdev(clean) if len(clean) >= 2 else None,
        })
    return summary


def write_summary_csv(summary: list[dict], path: Path) -> None:
    if not summary:
        Path(path).write_text("")
        return
    fieldnames = list(summary[0].keys())
    with open(path, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fieldnames)
        writer.writeheader()
        for row in summary:
            writer.writerow(row)


def main() -> int:
    import argparse
    p = argparse.ArgumentParser()
    p.add_argument("results_dir", type=Path)
    args = p.parse_args()
    raw = args.results_dir / "raw.jsonl"
    if not raw.exists():
        print(f"No raw.jsonl in {args.results_dir}", file=__import__("sys").stderr)
        return 1
    rows = load_jsonl(raw)
    summary = aggregate(rows)
    out = args.results_dir / "summary.csv"
    write_summary_csv(summary, out)
    print(f"Wrote {len(summary)} rows to {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cd benchmarks && python3 -m pytest perf_harness/tests/test_aggregate.py -v`
Expected: 5 passed.

- [ ] **Step 6: Commit**

```bash
git add perf_harness/aggregate.py perf_harness/tests/test_aggregate.py \
        perf_harness/tests/fixtures/sample_raw.jsonl
git commit -m "feat(perf_harness): aggregator with median+MAD summary CSV"
```

---

## Task 12: plots.py — matplotlib bar charts and RSS-over-time line plots

**Files:**
- Create: `perf_harness/plots.py`

This task does not use TDD because matplotlib output is bitmap-comparing PNGs, which is fragile. Instead, the verification step renders the fixture data and visually inspects the output PNG.

- [ ] **Step 1: Implement plots.py**

`perf_harness/plots.py`:
```python
"""Render bar charts and RSS-over-time line plots from aggregated results."""
from __future__ import annotations

import json
from collections import defaultdict
from pathlib import Path
from typing import Optional

import matplotlib

matplotlib.use("Agg")  # headless
import matplotlib.pyplot as plt
import numpy as np

from perf_harness.aggregate import aggregate, load_jsonl


HEADLINE_METRICS = [
    "wall_seconds",
    "peak_rss_kb",
    "perf.cycles",
    "perf.instructions",
    "perf.cache-misses",
    "perf.LLC-load-misses",
    "perf.dTLB-load-misses",
    "perf.branch-misses",
    "perf.page-faults",
    "perf.context-switches",
]


def render_all_plots(results_dir: Path) -> None:
    plots_dir = results_dir / "plots"
    plots_dir.mkdir(exist_ok=True)
    rows = load_jsonl(results_dir / "raw.jsonl")
    summary = aggregate(rows)

    for metric in HEADLINE_METRICS:
        _render_bar(summary, metric, plots_dir / f"{metric.replace('.', '_')}.png")

    _render_rss_curves(rows, plots_dir)


def _render_bar(summary: list[dict], metric: str, out: Path) -> None:
    data = [r for r in summary if r["metric"] == metric and r["median"] is not None]
    if not data:
        return
    benchmarks = sorted({r["benchmark"] for r in data})
    configs = sorted({r["config"] for r in data})

    x = np.arange(len(benchmarks))
    width = 0.8 / max(len(configs), 1)

    fig, ax = plt.subplots(figsize=(max(8, len(benchmarks) * 1.2), 5))
    for i, config in enumerate(configs):
        medians = []
        mads = []
        for b in benchmarks:
            cells = [r for r in data if r["benchmark"] == b and r["config"] == config]
            medians.append(cells[0]["median"] if cells else 0.0)
            mads.append(cells[0]["mad"] if cells and cells[0]["mad"] is not None else 0.0)
        ax.bar(x + i * width, medians, width, yerr=mads, label=config, capsize=3)

    ax.set_xticks(x + width * (len(configs) - 1) / 2)
    ax.set_xticklabels(benchmarks, rotation=30, ha="right")
    ax.set_ylabel(metric)
    ax.set_title(f"{metric} (median ± MAD across trials)")
    ax.legend(loc="upper left", fontsize="small", ncol=2)
    fig.tight_layout()
    fig.savefig(out, dpi=120)
    plt.close(fig)


def _render_rss_curves(rows: list[dict], plots_dir: Path) -> None:
    by_bench: dict[str, list[dict]] = defaultdict(list)
    for row in rows:
        if row.get("dropped") or row.get("status") != "ok":
            continue
        if not row.get("rss_curve"):
            continue
        by_bench[row["benchmark"]].append(row)

    for bench, entries in by_bench.items():
        fig, ax = plt.subplots(figsize=(10, 5))
        seen_configs: set[str] = set()
        for row in entries:
            cfg = row["config"]
            if cfg in seen_configs:
                continue  # one curve per config
            seen_configs.add(cfg)
            curve = row["rss_curve"]
            t = [(p[0] - curve[0][0]) / 1e9 for p in curve]
            rss_mb = [p[1] / 1024 for p in curve]
            ax.plot(t, rss_mb, label=cfg, linewidth=1.2)
        ax.set_xlabel("seconds")
        ax.set_ylabel("RSS (MB)")
        ax.set_title(f"{bench} — RSS over time")
        ax.legend(loc="best", fontsize="small", ncol=2)
        fig.tight_layout()
        fig.savefig(plots_dir / f"rss_over_time_{bench}.png", dpi=120)
        plt.close(fig)


def main() -> int:
    import argparse
    p = argparse.ArgumentParser()
    p.add_argument("results_dir", type=Path)
    args = p.parse_args()
    render_all_plots(args.results_dir)
    print(f"Rendered plots to {args.results_dir}/plots/")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

- [ ] **Step 2: Render plots from the fixture and verify PNGs are created**

Run:
```bash
cd benchmarks
mkdir -p /tmp/perf_harness_smoke
cp perf_harness/tests/fixtures/sample_raw.jsonl /tmp/perf_harness_smoke/raw.jsonl
python3 -m perf_harness.aggregate /tmp/perf_harness_smoke
python3 -m perf_harness.plots /tmp/perf_harness_smoke
ls /tmp/perf_harness_smoke/plots/
```
Expected: a list including `wall_seconds.png`, `peak_rss_kb.png`, `perf_cycles.png`, `perf_cache-misses.png`, `rss_over_time_lusearch.png`. Each PNG should be > 1 KB.

- [ ] **Step 3: (Optional) Open one of the PNGs to eyeball it**

Run: `open /tmp/perf_harness_smoke/plots/wall_seconds.png` (macOS).
Expected: a bar chart with `lusearch` on the x-axis, two bars (`c-glibc`, `java-g1`).

- [ ] **Step 4: Clean up the smoke output**

Run: `rm -rf /tmp/perf_harness_smoke`

- [ ] **Step 5: Commit**

```bash
git add perf_harness/plots.py
git commit -m "feat(perf_harness): matplotlib bar charts and RSS-over-time plots"
```

---

## Task 13: README.md — usage, host setup, example outputs

**Files:**
- Create: `perf_harness/README.md`

- [ ] **Step 1: Write the README**

`perf_harness/README.md`:
```markdown
# perf_harness

Cross-language performance measurement harness for the Hertz & Berger replication: runs the core 7 C ports and the matching Java DaCapo benchmarks under `perf stat` and produces a JSONL+CSV+plots results bundle.

**Linux only.** Requires `perf`, `taskset`, `/proc`, and a stock JDK 21+.

## Quick start

```bash
# from benchmarks/ on a Linux host
python3 -m perf_harness.run_harness --size small --trials 10
python3 -m perf_harness.aggregate perf_harness/results/<timestamp>
python3 -m perf_harness.plots     perf_harness/results/<timestamp>
```

## Host setup

1. Install `perf`:
   ```bash
   sudo apt install linux-tools-common linux-tools-generic linux-tools-$(uname -r)
   ```
2. Allow unprivileged perf access:
   ```bash
   sudo sysctl -w kernel.perf_event_paranoid=1
   ```
3. Install Python deps:
   ```bash
   pip install pyyaml matplotlib numpy pytest
   ```
4. Build all C benchmarks and allocator variants:
   ```bash
   for d in c-luindex c-lusearch c-sunflow c-xalan c-h2 c-zxing c-pmd; do
       (cd $d && make && make allocator-variants 2>/dev/null || true)
   done
   ```
5. Verify the registry loads:
   ```bash
   python3 -c "from perf_harness.registry import load_registry; print(len(load_registry('perf_harness/benchmarks.yaml')), 'benchmarks')"
   ```

## CLI flags

| Flag | Default | Description |
|---|---|---|
| `--size` | `small` | DaCapo size: `small`, `default`, `large` |
| `--trials` | `10` | Trials per (benchmark, config). Trial 0 is dropped unless `--keep-first`. |
| `--keep-first` | off | Keep trial 0 (do not drop the cold-cache outlier). |
| `--benchmarks` | all | Comma-separated subset (`lusearch,sunflow`). |
| `--tag-filter` | `core` | Tag filter from `benchmarks.yaml`. |
| `--java-configs` | `g1,parallel,zgc,serial` | Stock Java GCs to run. |
| `--c-allocators` | `glibc,mimalloc,jemalloc` | C allocator variants. Auto-skipped if binary missing. |
| `--with-oracle-gc` | off | Add Oracle GC config (interpreter mode, very slow). |
| `--java-path` | `$JAVA_HOME/bin/java` | Path to stock JDK. |
| `--dacapo-jar` | `dacapo-23.11-MR2-chopin.jar` | DaCapo jar location. |
| `--oracle-runner` | `../run_oracle_gc.sh` | Path to Oracle GC runner script. |
| `--cpu` | `0` | CPU to pin via `taskset -c`. |
| `--rss-interval-ms` | `20` | RSS poller interval. |
| `--output-dir` | `perf_harness/results/<UTC timestamp>` | Where to write outputs. |
| `--dry-run` | off | Print the matrix and commands without executing. |

## Outputs

For each run, the harness writes:
- `run_info.txt` — kernel, CPU, JDK version, git SHAs, args
- `raw.jsonl` — one line per executed run (ground truth, flushed after every line)
- `failures.log` — skips, crashes, timeouts
- `summary.csv` — long-format aggregated stats (median, MAD, mean, stdev) per (benchmark, config, metric)
- `plots/*.png` — bar charts per metric + RSS-over-time line plots

`aggregate.py` and `plots.py` are pure functions of `raw.jsonl`, so you can re-run them on an old results directory without re-running benchmarks.

## What `perf stat` measures for Java runs

`perf stat` wraps the **entire** `java` process: JVM startup, class loading, JIT compilation, all warmup iterations, the measured iteration, and JVM shutdown. It is **not** restricted to the iteration that DaCapo reports as "the measurement."

- **Cross-Java-config comparisons are valid.** All collectors do the same `-n K` warmup, so the ranking of `cycles`, `cache-misses`, etc. between G1, Parallel, ZGC, Serial reflects real collector differences.
- **Absolute C-vs-Java magnitudes are inflated on the Java side** by roughly a factor of `K`. Use the `dacapo_iter_ms` field (DaCapo's own iteration-N report) plus `wall_seconds` to scale perf-stat counters when comparing across languages.

A future enhancement (see spec §12) can use DaCapo's Callback API plus `perf stat --control=fifo:...` to gate counters to just the measured iteration. Out of scope for v1.

## Why median + MAD instead of mean + stdev

Java GC produces long-tail pause-time outliers that skew the mean of small-N samples. Median + MAD is robust to those outliers. The aggregator stores both, so you can pick whichever fits your analysis.

## Adding a new benchmark

Append an entry to `benchmarks.yaml`:

```yaml
- name: mybench
  tags: [core]   # or a custom tag, then run with --tag-filter
  description: "..."
  c:
    cwd: c-mybench
    binary: ./mybench
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    expected_seconds:
      small: 5
  java:
    dacapo_name: mybench
    warmup_iterations:
      small: 5
    expected_seconds:
      small: 30
    oracle_csv: "../oracles/mybench_{size}_liveness.csv"  # optional
```

That's the only change. The harness picks it up automatically.

## Tests

```bash
python3 -m pytest perf_harness/tests/ -v
```

41 unit tests, all macOS-runnable. The end-to-end smoke test must run on a Linux host (see project notes).
```

- [ ] **Step 2: Verify it renders OK in any markdown viewer**

Run: `cat perf_harness/README.md | head -40`
Expected: clean output, no syntax errors.

- [ ] **Step 3: Commit**

```bash
git add perf_harness/README.md
git commit -m "docs(perf_harness): README with usage, host setup, and adding-a-benchmark guide"
```

---

## Task 14: Linux smoke test (manual, on Linux host)

This task is run by the operator on a real Linux host after pulling the branch. It is not unit-tested. The goal is to confirm the full pipeline works end-to-end on one benchmark.

**Files:** none created — this is a verification checklist.

- [ ] **Step 1: Pull the branch on the Linux host**

```bash
git fetch origin
git checkout feat/c-fop  # or whichever branch holds the harness
git pull
cd benchmarks
```

- [ ] **Step 2: Verify host prerequisites**

```bash
which perf taskset
perf --version
python3 --version
java -version
ls dacapo-23.11-MR2-chopin.jar
cat /proc/sys/kernel/perf_event_paranoid  # should be <= 1
```
Expected: all present, `perf_event_paranoid` ≤ 1. Fix any gaps with the README's host-setup steps.

- [ ] **Step 3: Build at least one C benchmark**

```bash
cd c-lusearch && make && cd ..
```
Expected: `c-lusearch/lusearch` exists.

- [ ] **Step 4: Install Python deps**

```bash
pip install pyyaml matplotlib numpy pytest
```

- [ ] **Step 5: Run unit tests on the Linux host**

```bash
python3 -m pytest perf_harness/tests/ -v
```
Expected: 41 passed (same as on macOS — proves the harness is platform-portable for the unit-test layer).

- [ ] **Step 6: Dry-run the matrix expansion**

```bash
python3 -m perf_harness.run_harness --dry-run --benchmarks lusearch --size small --trials 3
```
Expected: prints `DRY` lines for `lusearch/c-glibc`, `lusearch/java-g1`, `lusearch/java-parallel`, `lusearch/java-zgc`, `lusearch/java-serial`. (Possibly also `c-mimalloc`/`c-jemalloc` if the variants exist.)

- [ ] **Step 7: Run a real 3-trial measurement on lusearch only**

```bash
python3 -m perf_harness.run_harness --benchmarks lusearch --size small --trials 3 --c-allocators glibc --java-configs g1
```
Expected:
- Two `RUN lusearch/...` lines on stderr
- `perf_harness/results/<timestamp>/raw.jsonl` with 6 lines (2 configs × 3 trials)
- `perf_harness/results/<timestamp>/run_info.txt` with kernel, CPU, JDK info
- No entries in `failures.log`

- [ ] **Step 8: Inspect the JSONL**

```bash
python3 -c "
import json
with open(sorted([p for p in __import__('pathlib').Path('perf_harness/results').iterdir()])[-1] / 'raw.jsonl') as f:
    for line in f:
        r = json.loads(line)
        print(r['benchmark'], r['config'], 'trial', r['trial'], 'wall', round(r['wall_seconds'], 3),
              'cycles', (r.get('perf_metrics') or {}).get('cycles', {}).get('value'),
              'rss_kb', r['peak_rss_kb'], 'dropped' if r['dropped'] else '')
"
```
Expected: 6 rows with non-null `cycles`, non-null `rss_kb`, increasing trial indices, trial 0 marked `dropped`. If `cycles` is `None`, the host doesn't expose HW counters — note in the project log and consider running on a different machine or as root.

- [ ] **Step 9: Run aggregator and plotter**

```bash
LATEST=$(ls -td perf_harness/results/*/ | head -1)
python3 -m perf_harness.aggregate "$LATEST"
python3 -m perf_harness.plots "$LATEST"
ls "$LATEST/plots/"
```
Expected: `summary.csv` with rows for `lusearch/c-glibc` and `lusearch/java-g1`; `plots/` containing `wall_seconds.png`, `peak_rss_kb.png`, `perf_cycles.png`, etc.

- [ ] **Step 10: Eyeball summary.csv**

```bash
head "$LATEST/summary.csv"
```
Expected: header row + data rows with `benchmark, config, metric, n_trials, median, mad, ...`. `n_trials=2` for each metric (trial 0 dropped from 3).

- [ ] **Step 11: Commit a results snapshot to the project log**

This is up to you — typically the operator commits the smallest first-run results bundle to a `perf_harness/results/.first_run/` directory and writes a one-paragraph note in the thesis log saying "harness validated on <host>, <date>, lusearch only, numbers in `summary.csv`."

- [ ] **Step 12: Run the full default-set sweep when ready**

```bash
python3 -m perf_harness.run_harness --size small --trials 10
LATEST=$(ls -td perf_harness/results/*/ | head -1)
python3 -m perf_harness.aggregate "$LATEST"
python3 -m perf_harness.plots "$LATEST"
```
Expected runtime at `small`/10 trials: roughly 30–45 minutes for the default config matrix. Add `--with-oracle-gc` for an extra 2–3 hours.

---

## Self-Review

### Spec coverage

| Spec section | Plan task |
|---|---|
| §5 directory layout | Task 1 |
| §6 benchmarks.yaml schema | Tasks 2, 3 |
| §7 run matrix + CLI flags | Task 10 |
| §8 per-run lifecycle (subprocess, RSS, timeout, harvest, JSONL flush) | Tasks 7, 8, 10 |
| §9 perf event set + CSV parsing + null handling | Tasks 5, 10 |
| §10 aggregation (CSV + plots) | Tasks 11, 12 |
| §11 statistics (10 trials, drop-first, median+MAD) | Task 9 |
| §12 JIT warmup via DaCapo `-n K` + iteration parsing | Tasks 4, 6 |
| §12 perf-stat scope limitation documentation | Task 13 (README) |
| §13 error handling (timeouts, crashes, missing files, unsupported counters) | Tasks 8, 10 |
| §14 determinism (taskset, schedtool, page-cache warmup, env hash, run_info) | Task 10 |
| §15 reads/writes/non-modifications | Tasks 10, 14 |

Page-cache warmup (one throwaway run per trial loop) is **not** in the plan as a separate task. It is mentioned in spec §8 step 1 and §14. **Adding it inline to Task 9** as a one-line modification: in `run_trials`, before the trial loop, call `run_one()` once and discard the result. Updating Task 9 step 4 to include this.

`schedtool` SCHED_FIFO escalation is also missing. It's optional in the spec ("if available"). **Adding it as an inline addition to Task 10's `_build_pin_prefix` helper.**

### Placeholder scan

- No "TBD" / "TODO" / "implement later" anywhere.
- All test bodies have actual assertions, all implementation steps have full code.
- All file paths are absolute relative to `benchmarks/`.
- No "similar to Task N" references.

### Type consistency

- `BenchmarkSpec`, `CSpec`, `JavaSpec`, `BuildContext`, `Command`, `RunResult`, `PerfMetric`, `DacapoResult`, `RssPoller`: all defined in their first-use task and referenced consistently afterward.
- `RunResult.dropped` is added in Task 9 step 3 (not part of Task 8) — flagged so the executor doesn't get confused.
- `run_one`, `run_trials`, `median_mad`, `parse_perf_csv`, `task_clock_seconds`, `parse_dacapo_stderr`, `load_registry`, `filter_by_tag`, `build_c_command`, `build_java_command`, `build_oracle_gc_command`, `aggregate`, `load_jsonl`, `write_summary_csv`, `render_all_plots`: all defined exactly once and called with consistent signatures.
- Field name `peak_rss_kb` consistent across `RunResult`, JSONL, aggregate, plots.

### Inline spec-coverage fixes

Two small additions to the plan as written above:

1. **Task 9 step 4** — add a page-cache warmup pass before the trial loop:
   ```python
   def run_trials(run_one, n_trials, keep_first, warmup_pass=True):
       if n_trials < 1:
           raise ValueError(...)
       if warmup_pass:
           run_one()  # discard — populates OS page cache
       results = []
       for i in range(n_trials):
           ...
   ```
   Add a test `test_run_trials_does_warmup_pass` that asserts `run_one` is called `n_trials + 1` times when `warmup_pass=True`. Default should be `True` in production but tests should pass `warmup_pass=False` to keep counts predictable. **Apply this when implementing Task 9.**

2. **Task 10 `_build_pin_prefix`** — extend to escalate to SCHED_FIFO if `schedtool` is available:
   ```python
   def _build_pin_prefix(cpu: int) -> list[str]:
       prefix: list[str] = []
       if shutil.which("taskset"):
           prefix += ["taskset", "-c", str(cpu)]
       if shutil.which("schedtool"):
           prefix = ["schedtool", "-R", "-p", "1", "-e"] + prefix
       return prefix
   ```
   No test change required — this is wiring inside the CLI driver, exercised by Task 14.

These fixes are small enough to apply during implementation rather than re-writing the affected steps inline above.

---

## Test count summary

| Task | Tests |
|---|---|
| 3 registry | 5 |
| 4 command_builder | 7 |
| 5 perf_parser | 6 |
| 6 dacapo_parser | 4 |
| 7 rss_poller | 6 |
| 8 runner | 5 |
| 9 trial_loop | 8 (+1 warmup-pass test from inline fix = 9) |
| 11 aggregate | 5 |
| **Total** | **47** |

All 47 are macOS-runnable. Only Task 14 requires Linux.
