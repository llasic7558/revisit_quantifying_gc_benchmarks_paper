# Remote C-vs-Java Phase 1 Sweep — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Land harness changes for opt-level + ASan axes, build ~119 variants on remote `54.175.13.237`, run preview C/Java sweep at default size with 3 trials, produce 5 plot families.

**Architecture:** Additive harness changes — new YAML keys (`c.opt_levels`, `c.asan`), new CLI flags (`--opt-levels`, `--with-asan`, `--asan-correctness-only`), new binary-naming convention (`<bench>_<opt>_<alloc>` and `<bench>_<opt>_asan`, plus a dedicated `<bench>_asan_correctness` binary). All existing behavior preserved when new flags are absent.

**Tech Stack:** Python 3.13+ (perf_harness), C (benchmark ports), GNU Make, perf (Linux), pytest.

**Spec:** `docs/superpowers/specs/2026-04-26-remote-c-sweep-design.md`.

---

## File map

| File | Status | Responsibility |
|---|---|---|
| `perf_harness/benchmarks.yaml` | Modify | Per-benchmark `c.opt_levels`, `c.asan`. |
| `perf_harness/registry.py` | Modify | Parse new fields onto `CSpec`. |
| `perf_harness/command_builder.py` | Modify | `build_c_command` takes opt + asan; new binary-name convention. |
| `perf_harness/run_harness.py` | Modify | New CLI flags; `_enumerate_configs` emits opt × alloc × asan triples; ASan-correctness mode. |
| `perf_harness/minheap_probe.py` | Create | Standalone binary-search minheap finder for xalan + h2. |
| `perf_harness/plots.py` | Modify | 3 new plot generators + arch-mismatch guard + multi-bundle loader. |
| `perf_harness/tests/test_registry.py` | Modify | Tests for new fields. |
| `perf_harness/tests/test_command_builder.py` | Modify | Tests for opt/asan binary naming. |
| `perf_harness/tests/test_run_harness.py` | Create | Tests for `_enumerate_configs` (currently no test file). |
| `perf_harness/tests/test_minheap_probe.py` | Create | Tests for binary search behavior with stub runner. |
| `perf_harness/tests/test_plots.py` | Create | Snapshot tests for new plot file presence. |
| `c-luindex/Makefile` … `c-pmd/Makefile` | Modify (×7) | Add `opt-variants` target. |
| `scripts/build_all_variants.sh` | Create | Idempotent orchestrator. |

---

## Phase A — Code changes (local)

Each task here ends with a commit. Push happens at start of Phase B.

### Task 1: Extend YAML schema + registry for `opt_levels` and `asan`

**Files:**
- Modify: `perf_harness/benchmarks.yaml` (7 core benchmark entries: luindex, lusearch, sunflow, xalan, h2, graphchi, biojava, zxing — note zxing is also "core")
- Modify: `perf_harness/registry.py:11-17` (CSpec dataclass), `perf_harness/registry.py:65-70` (parser)
- Test: `perf_harness/tests/test_registry.py`

- [ ] **Step 1.1: Write failing tests for new fields**

Append to `perf_harness/tests/test_registry.py`:

```python
def test_cspec_parses_opt_levels_and_asan(tmp_path):
    yaml_text = """
- name: bench
  tags: [core]
  description: ""
  c:
    cwd: c-bench
    binary: ./bench
    args: ["-s", "{size}"]
    allocator_variants: [glibc, mimalloc, jemalloc]
    opt_levels: [O0, O1, O2, O3]
    asan: true
    expected_seconds: {small: 1}
  java:
    dacapo_name: bench
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
"""
    p = tmp_path / "r.yaml"
    p.write_text(yaml_text)
    from perf_harness.registry import load_registry
    specs = load_registry(p)
    assert specs[0].c.opt_levels == ["O0", "O1", "O2", "O3"]
    assert specs[0].c.asan is True


def test_cspec_defaults_when_fields_missing(tmp_path):
    yaml_text = """
- name: bench
  tags: [core]
  description: ""
  c:
    cwd: c-bench
    binary: ./bench
    args: []
    allocator_variants: [glibc]
    expected_seconds: {small: 1}
  java:
    dacapo_name: bench
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
"""
    p = tmp_path / "r.yaml"
    p.write_text(yaml_text)
    from perf_harness.registry import load_registry
    specs = load_registry(p)
    assert specs[0].c.opt_levels == ["O2"]
    assert specs[0].c.asan is False
```

- [ ] **Step 1.2: Run failing tests**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest perf_harness/tests/test_registry.py::test_cspec_parses_opt_levels_and_asan \
       perf_harness/tests/test_registry.py::test_cspec_defaults_when_fields_missing -v
```
Expected: FAIL — `AttributeError: 'CSpec' object has no attribute 'opt_levels'`.

- [ ] **Step 1.3: Add fields to `CSpec` dataclass**

In `perf_harness/registry.py`, replace the `CSpec` dataclass:

```python
@dataclass
class CSpec:
    cwd: str
    binary: str
    args: list[str]
    allocator_variants: list[str]
    expected_seconds: dict[str, int]
    opt_levels: list[str] = None
    asan: bool = False

    def __post_init__(self):
        if self.opt_levels is None:
            self.opt_levels = ["O2"]
```

- [ ] **Step 1.4: Update `_parse_entry` to read the fields**

In `perf_harness/registry.py`, replace the `c=CSpec(...)` block inside `_parse_entry`:

```python
        c=CSpec(
            cwd=c_raw["cwd"],
            binary=c_raw["binary"],
            args=list(c_raw["args"]),
            allocator_variants=list(c_raw.get("allocator_variants", ["glibc"])),
            expected_seconds=dict(c_raw.get("expected_seconds", {})),
            opt_levels=list(c_raw.get("opt_levels", ["O2"])),
            asan=bool(c_raw.get("asan", False)),
        ),
```

- [ ] **Step 1.5: Run tests**

```bash
pytest perf_harness/tests/test_registry.py -v
```
Expected: PASS (all existing + 2 new).

- [ ] **Step 1.6: Add fields to the 7 core benchmark entries in `benchmarks.yaml`**

For each of `luindex`, `lusearch`, `sunflow`, `xalan`, `h2`, `graphchi`, `biojava`, `zxing` (under `c:` block, alongside `allocator_variants`), add:

```yaml
    opt_levels: [O0, O1, O2, O3]
    asan: true
```

Do **not** add to `lusearch-cpp`, `biojava-cpp-a1`, `biojava-cpp-a3`, or the `biojava-cpp-*-O*` variants — they keep their current behavior.

- [ ] **Step 1.7: Verify YAML loads cleanly**

```bash
python3 -c "from perf_harness.registry import load_registry; specs = [s for s in load_registry('perf_harness/benchmarks.yaml') if 'core' in s.tags and not s.name.endswith('-cpp') and 'cpp-' not in s.name]; print(len(specs), 'core benchmarks'); print({s.name: (s.c.opt_levels, s.c.asan) for s in specs})"
```
Expected: 8 core benchmarks (7 + zxing), each showing `(['O0','O1','O2','O3'], True)`.

- [ ] **Step 1.8: Commit**

```bash
git add perf_harness/registry.py perf_harness/tests/test_registry.py perf_harness/benchmarks.yaml
git commit -m "perf_harness: add opt_levels and asan to CSpec schema"
```

---

### Task 2: `command_builder` opt × allocator × asan binary naming

**Files:**
- Modify: `perf_harness/command_builder.py:34-44` (build_c_command)
- Test: `perf_harness/tests/test_command_builder.py`

**Naming convention:**
- `<bench>` → glibc, -O2 (existing default; unchanged)
- `<bench>_<alloc>` (e.g. `lusearch_mimalloc`) → mimalloc/jemalloc at -O2 (existing; unchanged)
- `<bench>_<opt>_<alloc>` (e.g. `lusearch_O3_mimalloc`, `lusearch_O0_glibc`) → new
- `<bench>_<opt>_asan` (e.g. `lusearch_O2_asan`) → ASan perf-axis binary
- `<bench>_asan_correctness` → dedicated correctness binary at -O1 -fsanitize=address -g

**Rule:** opt=O2 + alloc=glibc + asan=False reuses the existing default binary name; everything else uses the new convention.

- [ ] **Step 2.1: Write failing tests**

Append to `perf_harness/tests/test_command_builder.py`:

```python
import pytest
from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
from perf_harness.command_builder import build_c_command


def _spec():
    return BenchmarkSpec(
        name="lusearch",
        tags=["core"],
        description="",
        c=CSpec(
            cwd="c-lusearch",
            binary="./lusearch",
            args=["-s", "{size}"],
            allocator_variants=["glibc", "mimalloc", "jemalloc"],
            expected_seconds={"small": 1},
            opt_levels=["O0", "O1", "O2", "O3"],
            asan=True,
        ),
        java=JavaSpec(dacapo_name="lusearch", warmup_iterations={"small": 1}, expected_seconds={"small": 1}),
    )


def test_default_O2_glibc_uses_existing_name():
    cmd = build_c_command(_spec(), allocator="glibc", size="small", opt_level="O2", asan=False)
    assert cmd.argv[0] == "./lusearch"


def test_O2_mimalloc_uses_existing_alloc_suffix():
    cmd = build_c_command(_spec(), allocator="mimalloc", size="small", opt_level="O2", asan=False)
    assert cmd.argv[0] == "./lusearch_mimalloc"


def test_O3_glibc_uses_opt_alloc_form():
    cmd = build_c_command(_spec(), allocator="glibc", size="small", opt_level="O3", asan=False)
    assert cmd.argv[0] == "./lusearch_O3_glibc"


def test_O0_jemalloc_uses_opt_alloc_form():
    cmd = build_c_command(_spec(), allocator="jemalloc", size="small", opt_level="O0", asan=False)
    assert cmd.argv[0] == "./lusearch_O0_jemalloc"


def test_asan_perf_uses_opt_asan_form():
    cmd = build_c_command(_spec(), allocator="glibc", size="small", opt_level="O2", asan=True)
    assert cmd.argv[0] == "./lusearch_O2_asan"


def test_asan_correctness_uses_dedicated_binary():
    cmd = build_c_command(_spec(), allocator="glibc", size="small", opt_level="O1", asan=True, asan_correctness=True)
    assert cmd.argv[0] == "./lusearch_asan_correctness"


def test_unknown_opt_level_rejected():
    with pytest.raises(ValueError, match="opt_level"):
        build_c_command(_spec(), allocator="glibc", size="small", opt_level="O4", asan=False)
```

- [ ] **Step 2.2: Run failing tests**

```bash
pytest perf_harness/tests/test_command_builder.py -v
```
Expected: FAIL — `build_c_command() got an unexpected keyword argument 'opt_level'`.

- [ ] **Step 2.3: Update `build_c_command`**

In `perf_harness/command_builder.py`, replace the function body:

```python
def build_c_command(
    spec: BenchmarkSpec,
    allocator: str,
    size: str,
    opt_level: str = "O2",
    asan: bool = False,
    asan_correctness: bool = False,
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
```

- [ ] **Step 2.4: Run tests**

```bash
pytest perf_harness/tests/test_command_builder.py -v
```
Expected: all tests PASS.

- [ ] **Step 2.5: Commit**

```bash
git add perf_harness/command_builder.py perf_harness/tests/test_command_builder.py
git commit -m "perf_harness: build_c_command supports opt_level and asan flavors"
```

---

### Task 3: Harness CLI flags + config enumeration

**Files:**
- Modify: `perf_harness/run_harness.py:149-178` (`_enumerate_configs`, `_binary_exists`)
- Modify: `perf_harness/run_harness.py:181-201` (CLI parser)
- Modify: `perf_harness/run_harness.py:240-273` (run loop dispatch)
- Test: `perf_harness/tests/test_run_harness.py` (new)

**Config-label convention:**
- `c-O2-glibc` (existing default) — back-compat: when no opt-levels flag is passed, harness emits old labels (`c-glibc`, `c-mimalloc`, `c-jemalloc`).
- `c-<opt>-<alloc>` (new) — emitted when `--opt-levels` is non-default.
- `c-<opt>-asan` — ASan-perf cell.
- `c-asan-correctness` — single-trial cell when `--asan-correctness-only`.

- [ ] **Step 3.1: Write failing tests**

Create `perf_harness/tests/test_run_harness.py`:

```python
import argparse
import pytest
from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
from perf_harness.run_harness import _enumerate_configs


def _spec():
    return BenchmarkSpec(
        name="b",
        tags=["core"],
        description="",
        c=CSpec(
            cwd="c-b",
            binary="./b",
            args=[],
            allocator_variants=["glibc", "mimalloc", "jemalloc"],
            expected_seconds={"small": 1},
            opt_levels=["O0", "O1", "O2", "O3"],
            asan=True,
        ),
        java=JavaSpec(dacapo_name="b", warmup_iterations={"small": 1}, expected_seconds={"small": 1}),
    )


def _args(**over):
    base = dict(
        c_allocators="glibc,mimalloc,jemalloc",
        java_configs="g1,parallel,zgc,serial",
        java_heap_sizes="",
        with_oracle_gc=False,
        opt_levels="O2",          # default: keep old behavior
        with_asan=False,
        asan_correctness_only=False,
    )
    base.update(over)
    return argparse.Namespace(**base)


def test_default_emits_old_labels():
    cfgs = _enumerate_configs(_spec(), _args())
    c_labels = sorted(c for c, lang in cfgs if lang == "c")
    assert c_labels == ["c-glibc", "c-jemalloc", "c-mimalloc"]


def test_full_opt_sweep_emits_opt_alloc_labels():
    cfgs = _enumerate_configs(_spec(), _args(opt_levels="O0,O1,O2,O3"))
    c_labels = sorted(c for c, lang in cfgs if lang == "c")
    assert "c-O0-glibc" in c_labels
    assert "c-O3-jemalloc" in c_labels
    assert len([c for c in c_labels if not c.endswith("-asan")]) == 12  # 4×3


def test_with_asan_adds_asan_perf_cells_per_opt():
    cfgs = _enumerate_configs(_spec(), _args(opt_levels="O0,O1,O2,O3", with_asan=True))
    c_labels = [c for c, lang in cfgs if lang == "c"]
    assert sorted(c for c in c_labels if c.endswith("-asan")) == [
        "c-O0-asan", "c-O1-asan", "c-O2-asan", "c-O3-asan",
    ]


def test_asan_correctness_only_emits_single_cell_no_perf_axis():
    cfgs = _enumerate_configs(_spec(), _args(asan_correctness_only=True))
    assert cfgs == [("c-asan-correctness", "c")]
```

- [ ] **Step 3.2: Run failing tests**

```bash
pytest perf_harness/tests/test_run_harness.py -v
```
Expected: FAIL — `_enumerate_configs` doesn't accept `opt_levels` etc.

- [ ] **Step 3.3: Update `_enumerate_configs`**

In `perf_harness/run_harness.py`, replace `_enumerate_configs`:

```python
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
```

- [ ] **Step 3.4: Add CLI flags**

In `perf_harness/run_harness.py`, inside `main()`'s `parser`, add (after the existing `--c-allocators` line):

```python
    parser.add_argument("--opt-levels", default="O2",
                        help="comma-separated opt levels (e.g. O0,O1,O2,O3)")
    parser.add_argument("--with-asan", action="store_true",
                        help="add an ASan perf-axis variant per opt level")
    parser.add_argument("--asan-correctness-only", action="store_true",
                        help="run a single ASan correctness pass per benchmark; no perf-stat")
```

- [ ] **Step 3.5: Update run-loop dispatch to pass opt/asan**

In `perf_harness/run_harness.py`, replace the `if lang == "c":` branch inside `main()`:

```python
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
                        cmd = build_c_command(spec, allocator=alloc, size=args.size,
                                              opt_level=opt, asan=asan,
                                              asan_correctness=correctness)
```

- [ ] **Step 3.6: Update `_binary_exists` to know about opt/asan**

Replace `_binary_exists` in `run_harness.py`:

```python
def _binary_exists(
    spec: BenchmarkSpec,
    allocator: str = "glibc",
    opt_level: str = "O2",
    asan: bool = False,
    asan_correctness: bool = False,
) -> bool:
    base = spec.c.binary
    if asan_correctness:
        binary = f"{base}_asan_correctness"
    elif asan:
        binary = f"{base}_{opt_level}_asan"
    elif opt_level == "O2" and allocator == "glibc":
        binary = base
    elif opt_level == "O2":
        binary = f"{base}_{allocator}"
    else:
        binary = f"{base}_{opt_level}_{allocator}"
    return (Path(spec.c.cwd) / binary).exists()
```

- [ ] **Step 3.7: Run tests**

```bash
pytest perf_harness/tests/test_run_harness.py perf_harness/tests/test_command_builder.py -v
```
Expected: all PASS.

- [ ] **Step 3.8: Commit**

```bash
git add perf_harness/run_harness.py perf_harness/tests/test_run_harness.py
git commit -m "perf_harness: --opt-levels, --with-asan, --asan-correctness-only flags"
```

---

### Task 4: ASan-correctness mode (status-only, no perf-stat)

**Files:**
- Modify: `perf_harness/run_harness.py` (skip `perf stat` wrapping when correctness-only)
- Test: `perf_harness/tests/test_run_harness.py`

ASan-correctness runs once per benchmark, fail-fast. Don't collect HW counters; just record exit status and ASan output.

- [ ] **Step 4.1: Write failing test**

Append to `perf_harness/tests/test_run_harness.py`:

```python
def test_asan_correctness_run_skips_perf_prefix(monkeypatch, tmp_path):
    """When --asan-correctness-only, runner is invoked without perf stat."""
    from perf_harness import run_harness as rh

    captured = {}

    def fake_run_one(argv, cwd, perf_prefix, cpu_pin_prefix, timeout_seconds, rss_interval_ms):
        captured["perf_prefix"] = list(perf_prefix)
        from perf_harness.runner import RunResult
        return RunResult(
            status="ok", exit_code=0, wall_seconds=0.1, peak_rss_kb=1000,
            stdout_tail="", stderr_tail="", perf={}, rss_curve=[], dropped=False,
        )

    monkeypatch.setattr(rh, "run_one", fake_run_one)
    # Build minimal argv simulating --asan-correctness-only
    monkeypatch.chdir(tmp_path)
    (tmp_path / "perf_harness").mkdir()
    (tmp_path / "perf_harness/benchmarks.yaml").write_text("""
- name: t
  tags: [core]
  description: ""
  c:
    cwd: c-t
    binary: ./t
    args: []
    allocator_variants: [glibc]
    opt_levels: [O0, O1]
    asan: true
    expected_seconds: {small: 1}
  java:
    dacapo_name: t
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
""")
    (tmp_path / "c-t").mkdir()
    (tmp_path / "c-t/t_asan_correctness").touch()
    rc = rh.main_with_argv([
        "--registry", "perf_harness/benchmarks.yaml",
        "--size", "small",
        "--trials", "1",
        "--keep-first",
        "--asan-correctness-only",
        "--output-dir", str(tmp_path / "out"),
        "--c-allocators", "glibc",
    ])
    assert rc == 0
    assert captured["perf_prefix"] == []     # NO perf stat wrapper
```

- [ ] **Step 4.2: Run failing test**

```bash
pytest perf_harness/tests/test_run_harness.py::test_asan_correctness_run_skips_perf_prefix -v
```
Expected: FAIL — `main_with_argv` doesn't exist yet.

- [ ] **Step 4.3: Refactor `main()` to expose `main_with_argv`**

In `perf_harness/run_harness.py`, replace the bottom of the file:

```python
def main_with_argv(argv: list[str] | None = None) -> int:
    parser = _build_parser()
    args = parser.parse_args(argv)
    return _run(args)


def main() -> int:
    return main_with_argv(None)
```

Extract everything currently inside `main()` (after `args = parser.parse_args()`) into a new `_run(args)` function. Extract the `parser = argparse.ArgumentParser(...)` block plus all `parser.add_argument(...)` lines into `_build_parser()`.

- [ ] **Step 4.4: Suppress perf prefix in correctness mode and force trials=1**

In `_run(args)`, after `perf_prefix = _build_perf_prefix()` add:

```python
    if args.asan_correctness_only:
        perf_prefix = []                   # ASan output goes to stderr, not perf-stat
        args.trials = 1
        args.keep_first = True
```

- [ ] **Step 4.5: Run tests**

```bash
pytest perf_harness/tests/test_run_harness.py -v
```
Expected: PASS.

- [ ] **Step 4.6: Commit**

```bash
git add perf_harness/run_harness.py perf_harness/tests/test_run_harness.py
git commit -m "perf_harness: asan-correctness mode — single trial, no perf-stat"
```

---

### Task 5: Minheap probe utility

**Files:**
- Create: `perf_harness/minheap_probe.py`
- Test: `perf_harness/tests/test_minheap_probe.py` (new)

**Behavior:** Binary search the smallest `-Xmx` (in MiB, integer) that runs the benchmark to completion `K` consecutive times without OOM. Caches result in `perf_harness/minheap_cache.json` keyed on `(benchmark, size, gc, dacapo_jar_sha)`.

- [ ] **Step 5.1: Write failing tests**

Create `perf_harness/tests/test_minheap_probe.py`:

```python
import pytest
from perf_harness.minheap_probe import binary_search_minheap


def test_binary_search_finds_boundary():
    # Stub probe: succeeds at >= 128 MiB, fails below.
    calls = []
    def probe(mb: int) -> bool:
        calls.append(mb)
        return mb >= 128
    result = binary_search_minheap(lo=16, hi=2048, probe=probe, k=2)
    assert result == 128
    assert all(call_mb in (16, 32, 64, 128, 256, 512, 1024, 2048, 96, 112, 120, 124, 126, 127) or call_mb >= 128 for call_mb in calls)


def test_binary_search_returns_none_when_hi_insufficient():
    def probe(mb: int) -> bool:
        return mb >= 4096
    assert binary_search_minheap(lo=16, hi=2048, probe=probe, k=2) is None


def test_k_consecutive_required():
    """Flaky succeed-at-128: k=3 must find a higher boundary."""
    state = {"counter": 0}
    def probe(mb: int) -> bool:
        # 50% flake at 128, solid at 256+
        if mb >= 256:
            return True
        state["counter"] += 1
        return state["counter"] % 2 == 0
    result = binary_search_minheap(lo=16, hi=512, probe=probe, k=3)
    assert result == 256
```

- [ ] **Step 5.2: Run failing tests**

```bash
pytest perf_harness/tests/test_minheap_probe.py -v
```
Expected: FAIL — module does not exist.

- [ ] **Step 5.3: Implement `minheap_probe.py`**

Create `perf_harness/minheap_probe.py`:

```python
"""Binary-search the smallest -Xmx (MiB) that runs a benchmark K times in a row.

Used to re-baseline minheap for benchmarks whose code/workload changed.
Caches results in perf_harness/minheap_cache.json.
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path
from typing import Callable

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


def _run_dacapo(java: str, jar: str, gc: str, bench: str, size: str, mb: int,
                timeout: int = 600) -> bool:
    cmd = [
        java, f"-XX:+Use{gc}", f"-Xms{mb}m", f"-Xmx{mb}m",
        "-jar", jar, "-s", size, "-n", "1", "--no-validation", bench,
    ]
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=timeout)
        return r.returncode == 0
    except subprocess.TimeoutExpired:
        return False


_GC_NAME = {"g1": "G1GC", "parallel": "ParallelGC",
            "zgc": "ZGC", "serial": "SerialGC"}


def main() -> int:
    p = argparse.ArgumentParser(description="Probe minheap for a DaCapo benchmark.")
    p.add_argument("benchmark")
    p.add_argument("--size", default="default")
    p.add_argument("--gc", default="g1", choices=list(_GC_NAME))
    p.add_argument("--lo", type=int, default=16)
    p.add_argument("--hi", type=int, default=8192)
    p.add_argument("--k", type=int, default=2,
                   help="consecutive successes required at a heap size")
    p.add_argument("--java", default="java")
    p.add_argument("--jar", default="dacapo-23.11-MR2-chopin.jar")
    p.add_argument("--no-cache", action="store_true")
    args = p.parse_args()

    cache = {}
    if CACHE_PATH.exists() and not args.no_cache:
        cache = json.loads(CACHE_PATH.read_text())
    cache_key = f"{args.benchmark}|{args.size}|{args.gc}"
    if cache_key in cache and not args.no_cache:
        print(f"cached: {cache[cache_key]} MiB", file=sys.stderr)
        print(cache[cache_key])
        return 0

    def probe(mb: int) -> bool:
        print(f"  probing {mb} MiB ...", file=sys.stderr, end=" ", flush=True)
        ok = _run_dacapo(args.java, args.jar, _GC_NAME[args.gc],
                         args.benchmark, args.size, mb)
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
```

- [ ] **Step 5.4: Run tests**

```bash
pytest perf_harness/tests/test_minheap_probe.py -v
```
Expected: PASS.

- [ ] **Step 5.5: Commit**

```bash
git add perf_harness/minheap_probe.py perf_harness/tests/test_minheap_probe.py
git commit -m "perf_harness: binary-search minheap probe utility"
```

---

### Task 6: New plot generators

**Files:**
- Modify: `perf_harness/plots.py` (4 new generators + a config-decoder helper)
- Test: `perf_harness/tests/test_plots.py` (new)

**New plots:**
1. `exec_time_by_opt.png` per benchmark — bars across O0..O3, grouped by build-flavor.
2. `allocator_deepdive.png` (single composite) — 7 rows × 2 cols (-O2, -O3), with delta panel.
3. `asan_overhead.png` (single composite) — bars per benchmark/opt with ASan overlay.
4. `heap_sweep_dacapo_normalized.png` per Java benchmark — H&B-faithful chart.
   Y = `dacapo_iter_seconds / c-glibc.wall_seconds`, normalized so c-glibc lies
   at 1.0; X = heap multiplier. Uses DaCapo's measured-iteration time so
   JVM startup/JIT noise is excluded. `aggregate.py` already produces
   `dacapo_iter_seconds`; this generator is new.

Existing `_render_heap_sweep` and `_render_heap_sweep_normalized` (wall-time
versions) already handle heap-sweep curves and are kept as-is; only the
multi-bundle source plumbing is new (Task 7 covers that).

- [ ] **Step 6.1: Write failing tests**

Create `perf_harness/tests/test_plots.py`:

```python
import json
from pathlib import Path
import pytest
from perf_harness.plots import render_all_plots


def _write_min_bundle(tmp_path: Path, rows: list[dict]) -> Path:
    bundle = tmp_path / "bundle"
    bundle.mkdir()
    with (bundle / "raw.jsonl").open("w") as f:
        for r in rows:
            f.write(json.dumps(r) + "\n")
    (bundle / "run_info.txt").write_text('{"cpu_model": "x86_64-test"}')
    return bundle


def _make_row(bench: str, config: str, wall: float, trial: int = 1) -> dict:
    return {
        "benchmark": bench, "config": config, "lang": "c", "size": "default",
        "trial": trial, "status": "ok", "exit_code": 0, "dropped": False,
        "wall_seconds": wall, "peak_rss_kb": 100_000,
        "perf": {}, "rss_curve": [], "stdout_tail": "", "stderr_tail": "",
    }


def test_exec_time_by_opt_plot_is_generated(tmp_path):
    rows = []
    for opt in ("O0", "O1", "O2", "O3"):
        for alloc in ("glibc", "mimalloc", "jemalloc"):
            for trial in range(2):
                rows.append(_make_row("lusearch", f"c-{opt}-{alloc}", 1.0 + trial * 0.01))
        for trial in range(2):
            rows.append(_make_row("lusearch", f"c-{opt}-asan", 3.5))
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/lusearch/exec_time_by_opt.png").exists()


def test_allocator_deepdive_plot_is_generated(tmp_path):
    rows = []
    for bench in ("luindex", "lusearch"):
        for opt in ("O2", "O3"):
            for alloc in ("glibc", "mimalloc", "jemalloc"):
                for trial in range(2):
                    rows.append(_make_row(bench, f"c-{opt}-{alloc}", 1.0 + trial * 0.01))
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/allocator_deepdive.png").exists()


def test_asan_overhead_plot_is_generated(tmp_path):
    rows = []
    for bench in ("lusearch", "luindex"):
        for opt in ("O0", "O2"):
            for trial in range(2):
                rows.append(_make_row(bench, f"c-{opt}-glibc", 1.0))
                rows.append(_make_row(bench, f"c-{opt}-asan", 3.0))
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/asan_overhead.png").exists()


def test_heap_sweep_dacapo_normalized_plot_is_generated(tmp_path):
    """H&B-faithful: dacapo_iter_seconds normalized to c-glibc wall_seconds."""
    rows = []
    # C baseline (lang=c, has wall_seconds, no dacapo_iter_seconds)
    for trial in range(2):
        rows.append(_make_row("luindex", "c-O2-glibc", 10.0, trial))
        rows.append(_make_row("luindex", "c-O2-mimalloc", 9.8, trial))
    # Java heap sweep with dacapo_iter_seconds populated
    for gc in ("g1", "parallel"):
        for hs, dac in [("128m", 14.0), ("256m", 12.0), ("512m", 11.0), ("1g", 10.5)]:
            for trial in range(2):
                row = _make_row("luindex", f"java-{gc}-Xmx{hs}", dac + 2.0, trial)
                row["lang"] = "java"
                row["dacapo_iter_seconds"] = dac
                rows.append(row)
    bundle = _write_min_bundle(tmp_path, rows)
    render_all_plots(bundle)
    assert (bundle / "plots/luindex/heap_sweep_dacapo_normalized.png").exists()
```

- [ ] **Step 6.2: Run failing tests**

```bash
pytest perf_harness/tests/test_plots.py -v
```
Expected: FAIL — plot files missing because generators don't exist yet.

- [ ] **Step 6.3: Add config-decoder helper at top of `plots.py`**

In `perf_harness/plots.py`, after the imports (around line 24), add:

```python
import re

_C_OPT_RE = re.compile(r"^c-(O[0-3])-(glibc|mimalloc|jemalloc|asan)$")


def _decode_c_config(cfg: str) -> tuple[str | None, str | None]:
    """Return (opt_level, flavor) for a c-O<N>-<flavor> label, else (None, None)."""
    m = _C_OPT_RE.match(cfg)
    if not m:
        return (None, None)
    return (m.group(1), m.group(2))
```

- [ ] **Step 6.4: Add `_render_exec_time_by_opt` to `plots.py`**

Append to `perf_harness/plots.py`:

```python
def _render_exec_time_by_opt(bench: str, summary: list[dict], out_dir: Path) -> None:
    """Bars across O0..O3, grouped by flavor, for one benchmark."""
    opts = ["O0", "O1", "O2", "O3"]
    flavors = ["glibc", "mimalloc", "jemalloc", "asan"]
    flavor_color = {
        "glibc": "#1f77b4", "mimalloc": "#2ca02c",
        "jemalloc": "#ff7f0e", "asan": "#7f7f7f",
    }

    grid: dict[tuple[str, str], tuple[float, float]] = {}
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        opt, flav = _decode_c_config(r["config"])
        if opt and flav:
            grid[(opt, flav)] = (r["median"], r.get("mad") or 0.0)
    if not grid:
        return

    fig, ax = plt.subplots(figsize=(8, 4))
    width = 0.2
    x = np.arange(len(opts))
    for i, flav in enumerate(flavors):
        meds = [grid.get((o, flav), (0.0, 0.0))[0] for o in opts]
        mads = [grid.get((o, flav), (0.0, 0.0))[1] for o in opts]
        ax.bar(x + i * width, meds, width, yerr=mads, capsize=3,
               label=flav, color=flavor_color[flav], edgecolor="black", linewidth=0.3)
    ax.set_xticks(x + 1.5 * width)
    ax.set_xticklabels(opts)
    ax.set_xlabel("Optimization level")
    ax.set_ylabel("Wall time (s)")
    ax.set_title(f"{bench} — wall time by opt × flavor (median ± MAD)")
    ax.legend(loc="best", fontsize=9)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(out_dir / "exec_time_by_opt.png", dpi=140)
    plt.close(fig)
```

- [ ] **Step 6.5: Add `_render_allocator_deepdive`**

Append to `plots.py`:

```python
def _render_allocator_deepdive(summary: list[dict], plots_dir: Path) -> None:
    """7-row × 2-col composite at -O2 and -O3, plus delta panel."""
    benchmarks = sorted({r["benchmark"] for r in summary})
    rows: list[tuple[str, dict]] = []
    for bench in benchmarks:
        per_opt = {}
        for opt in ("O2", "O3"):
            per_alloc = {}
            for alloc in ("glibc", "mimalloc", "jemalloc"):
                cfg = f"c-{opt}-{alloc}"
                cell = next((r for r in summary
                             if r["benchmark"] == bench and r["config"] == cfg
                             and r["metric"] == "wall_seconds"), None)
                if cell and cell["median"] is not None:
                    per_alloc[alloc] = (cell["median"], cell.get("mad") or 0.0)
            per_opt[opt] = per_alloc
        if any(per_opt.values()):
            rows.append((bench, per_opt))
    if not rows:
        return

    fig, axs = plt.subplots(len(rows), 3, figsize=(12, 2.4 * len(rows)),
                            squeeze=False)
    for r, (bench, per_opt) in enumerate(rows):
        for c, opt in enumerate(("O2", "O3")):
            ax = axs[r][c]
            data = per_opt.get(opt, {})
            allocs = ["glibc", "mimalloc", "jemalloc"]
            meds = [data.get(a, (0.0, 0.0))[0] for a in allocs]
            mads = [data.get(a, (0.0, 0.0))[1] for a in allocs]
            ax.bar(allocs, meds, yerr=mads, capsize=3,
                   color=["#1f77b4", "#2ca02c", "#ff7f0e"],
                   edgecolor="black", linewidth=0.3)
            ax.set_title(f"{bench} @ -{opt}", fontsize=9)
            ax.set_ylabel("wall (s)" if c == 0 else "")
            ax.tick_params(labelsize=8)

        # Delta panel: percent vs glibc, averaged over O2/O3.
        ax = axs[r][2]
        deltas = {a: [] for a in ("mimalloc", "jemalloc")}
        for opt in ("O2", "O3"):
            data = per_opt.get(opt, {})
            base = data.get("glibc", (None, 0.0))[0]
            if not base:
                continue
            for a in deltas:
                v = data.get(a, (None, 0.0))[0]
                if v is not None:
                    deltas[a].append((v - base) / base * 100.0)
        for a in deltas:
            deltas[a] = sum(deltas[a]) / len(deltas[a]) if deltas[a] else 0.0
        names = list(deltas)
        vals = [deltas[a] for a in names]
        colors = ["#2ca02c", "#ff7f0e"]
        ax.bar(names, vals, color=colors, edgecolor="black", linewidth=0.3)
        ax.axhline(0, linewidth=0.6, color="black")
        ax.set_title("Δ% vs glibc", fontsize=9)
        ax.set_ylabel("%" if r == 0 else "")
        ax.tick_params(labelsize=8)

    fig.suptitle("Allocator deep-dive (median wall time, MAD bars)", fontsize=11)
    fig.tight_layout(rect=[0, 0, 1, 0.97])
    fig.savefig(plots_dir / "allocator_deepdive.png", dpi=140)
    plt.close(fig)
```

- [ ] **Step 6.6: Add `_render_asan_overhead`**

Append to `plots.py`:

```python
def _render_asan_overhead(summary: list[dict], plots_dir: Path) -> None:
    """For each (bench, opt), overlay ASan-perf as a translucent bar over glibc."""
    benchmarks = sorted({r["benchmark"] for r in summary})
    opts = ["O0", "O1", "O2", "O3"]

    rows: list[tuple[str, dict]] = []
    for bench in benchmarks:
        per_opt: dict[str, tuple[float, float]] = {}
        for opt in opts:
            base = next((r for r in summary
                         if r["benchmark"] == bench and r["config"] == f"c-{opt}-glibc"
                         and r["metric"] == "wall_seconds" and r["median"] is not None), None)
            asan = next((r for r in summary
                         if r["benchmark"] == bench and r["config"] == f"c-{opt}-asan"
                         and r["metric"] == "wall_seconds" and r["median"] is not None), None)
            if base and asan:
                per_opt[opt] = (base["median"], asan["median"])
        if per_opt:
            rows.append((bench, per_opt))
    if not rows:
        return

    fig, ax = plt.subplots(figsize=(max(8, len(rows) * 1.5), 5))
    bench_x = np.arange(len(rows))
    width = 0.2
    for i, opt in enumerate(opts):
        bases = [r[1].get(opt, (0.0, 0.0))[0] for r in rows]
        asans = [r[1].get(opt, (0.0, 0.0))[1] for r in rows]
        ax.bar(bench_x + i * width, bases, width, label=f"glibc {opt}",
               color="#1f77b4", alpha=0.6, edgecolor="black", linewidth=0.3)
        ax.bar(bench_x + i * width, asans, width, label=f"asan {opt}",
               color="#7f7f7f", alpha=0.4, edgecolor="black", linewidth=0.3)
    ax.set_xticks(bench_x + 1.5 * width)
    ax.set_xticklabels([r[0] for r in rows], rotation=30, ha="right")
    ax.set_ylabel("Wall time (s)")
    ax.set_title("ASan overhead — translucent overlay over glibc baseline")
    ax.legend(loc="upper left", fontsize=8, ncol=4)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(plots_dir / "asan_overhead.png", dpi=140)
    plt.close(fig)
```

- [ ] **Step 6.7: Add `_render_heap_sweep_dacapo_normalized`**

Append to `plots.py`:

```python
def _render_heap_sweep_dacapo_normalized(
    bench: str, summary: list[dict], out_dir: Path,
) -> None:
    """Hertz & Berger normalized chart, but with DaCapo iteration time on Y.

    Y = median(dacapo_iter_seconds) / median(c-glibc wall_seconds)
    Mirrors the existing _render_heap_sweep_normalized but uses the harness's
    `dacapo_iter_seconds` metric so JVM startup/JIT noise are excluded.
    """
    import re
    heap_re = re.compile(r"^java-(\w+)-Xmx(.+)$")

    # C-glibc wall_seconds median is the denominator (== 1.0 reference).
    c_glibc = next((r for r in summary
                    if r["benchmark"] == bench and r["config"] == "c-glibc"
                    and r["metric"] == "wall_seconds" and r["median"] is not None),
                   None)
    # Fall back to c-O2-glibc when the new naming scheme is in use.
    if c_glibc is None:
        c_glibc = next((r for r in summary
                        if r["benchmark"] == bench and r["config"] == "c-O2-glibc"
                        and r["metric"] == "wall_seconds" and r["median"] is not None),
                       None)
    if c_glibc is None or c_glibc["median"] in (None, 0):
        return
    denom = c_glibc["median"]

    gc_data: dict[str, list[tuple[str, float, float]]] = defaultdict(list)
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "dacapo_iter_seconds" or r["median"] is None:
            continue
        m = heap_re.match(r["config"])
        if m:
            gc_data[m.group(1)].append((m.group(2), r["median"], r.get("mad") or 0.0))
    if not gc_data:
        return

    fig, ax = plt.subplots(figsize=(10, 5))
    for gc_name, points in sorted(gc_data.items()):
        points.sort(key=lambda p: _parse_heap_bytes(p[0]))
        labels = [p[0] for p in points]
        norm = [p[1] / denom for p in points]
        norm_mads = [p[2] / denom for p in points]
        ax.errorbar(labels, norm, yerr=norm_mads, marker="o", capsize=4,
                    label=f"java-{gc_name}", color=_config_color(f"java-{gc_name}"),
                    linewidth=1.5)

    # C horizontal references (also normalized to denom = c-glibc wall).
    for r in summary:
        if r["benchmark"] != bench or r["metric"] != "wall_seconds" or r["median"] is None:
            continue
        cfg = r["config"]
        if not (cfg == "c-glibc" or cfg == "c-O2-glibc"
                or cfg.startswith("c-mimalloc") or cfg.startswith("c-jemalloc")
                or cfg.startswith("c-O2-mimalloc") or cfg.startswith("c-O2-jemalloc")):
            continue
        ax.axhline(y=r["median"] / denom, linestyle="--" if "glibc" in cfg else ":",
                   linewidth=1, color=_config_color(cfg), label=cfg, alpha=0.7)

    ax.set_xlabel("Heap size (-Xmx)  (H&B x-axis)")
    ax.set_ylabel("DaCapo iteration time (s) / c-glibc  (H&B y-axis)")
    ax.set_title(f"{bench} — Normalized GC overhead (Hertz & Berger style)",
                 fontsize=12, fontweight="bold")
    ax.legend(loc="best", fontsize=8, ncol=2)
    ax.yaxis.grid(True, alpha=0.3)
    fig.tight_layout()
    out_dir.mkdir(exist_ok=True)
    fig.savefig(out_dir / "heap_sweep_dacapo_normalized.png", dpi=140)
    plt.close(fig)
```

- [ ] **Step 6.8: Wire all four new generators into `render_all_plots`**

In `render_all_plots`, replace the block:

```python
    # Cross-benchmark overview charts
    _render_overview_bars(summary, plots_dir)
    _render_overview_rss(rows, plots_dir)
```

with:

```python
    # Cross-benchmark overview charts
    _render_overview_bars(summary, plots_dir)
    _render_overview_rss(rows, plots_dir)

    # New: opt-level + allocator + ASan plots
    for bench in benchmarks:
        bench_dir = plots_dir / bench
        bench_dir.mkdir(exist_ok=True)
        _render_exec_time_by_opt(bench, summary, bench_dir)
        _render_heap_sweep_dacapo_normalized(bench, summary, bench_dir)
    _render_allocator_deepdive(summary, plots_dir)
    _render_asan_overhead(summary, plots_dir)
```

- [ ] **Step 6.9: Run tests**

```bash
pytest perf_harness/tests/test_plots.py -v
```
Expected: PASS (4 plot tests).

- [ ] **Step 6.10: Commit**

```bash
git add perf_harness/plots.py perf_harness/tests/test_plots.py
git commit -m "perf_harness: add exec-time-by-opt, allocator deep-dive, asan-overhead, H&B-normalized plots"
```

---

### Task 7: Multi-bundle loading + arch-mismatch guard

**Files:**
- Modify: `perf_harness/plots.py` (CLI + `render_all_plots` accepts list of bundles)
- Test: `perf_harness/tests/test_plots.py`

- [ ] **Step 7.1: Write failing tests**

Append to `perf_harness/tests/test_plots.py`:

```python
def test_multi_bundle_merges_rows(tmp_path):
    rows_a = [_make_row("xalan", "c-O2-glibc", 1.0, t) for t in range(2)]
    rows_b = [_make_row("xalan", f"java-g1-Xmx{h}", 2.0, t)
              for h in ("128m", "256m") for t in range(2)]
    bundle_a = _write_min_bundle(tmp_path / "a", rows_a)
    bundle_b = _write_min_bundle(tmp_path / "b", rows_b)
    out = tmp_path / "out"
    out.mkdir()
    from perf_harness.plots import render_all_plots
    render_all_plots(out, sources=[bundle_a, bundle_b])
    assert (out / "plots/xalan/heap_sweep.png").exists()


def test_arch_mismatch_rejected(tmp_path):
    a = _write_min_bundle(tmp_path / "a", [_make_row("x", "c-O2-glibc", 1.0)])
    b = a.parent.parent / "b" / "bundle"
    b.parent.mkdir()
    b.mkdir()
    (b / "raw.jsonl").write_text(json.dumps(_make_row("x", "java-g1", 1.0)) + "\n")
    (b / "run_info.txt").write_text('{"cpu_model": "aarch64-graviton"}')
    out = tmp_path / "out"
    out.mkdir()
    from perf_harness.plots import render_all_plots
    with pytest.raises(ValueError, match="CPU"):
        render_all_plots(out, sources=[a, b])
```

- [ ] **Step 7.2: Run failing tests**

```bash
pytest perf_harness/tests/test_plots.py::test_multi_bundle_merges_rows perf_harness/tests/test_plots.py::test_arch_mismatch_rejected -v
```
Expected: FAIL — `render_all_plots` does not take `sources`.

- [ ] **Step 7.3: Update `render_all_plots`**

In `perf_harness/plots.py`, replace the function signature and top:

```python
def render_all_plots(results_dir: Path, sources: list[Path] | None = None) -> None:
    """Render plots into `results_dir/plots/`.

    If `sources` is given, merges raw.jsonl from each source bundle.
    Otherwise reads `results_dir/raw.jsonl` (back-compat).
    """
    plots_dir = results_dir / "plots"
    plots_dir.mkdir(exist_ok=True)

    if sources:
        # Arch-mismatch guard.
        vendors = []
        for s in sources:
            info_path = Path(s) / "run_info.txt"
            if info_path.exists():
                try:
                    vendors.append(json.loads(info_path.read_text()).get("cpu_model", "unknown"))
                except (ValueError, OSError):
                    vendors.append("unknown")
        def _arch(v: str) -> str:
            v = v.lower()
            if "aarch64" in v or "arm" in v or "graviton" in v:
                return "arm64"
            if "x86" in v or "amd" in v or "intel" in v:
                return "x86_64"
            return "unknown"
        archs = {_arch(v) for v in vendors if v != "unknown"}
        if len(archs) > 1:
            raise ValueError(f"CPU architecture mismatch across bundles: {vendors}")

        rows = []
        for s in sources:
            rows.extend(load_jsonl(Path(s) / "raw.jsonl"))
    else:
        rows = load_jsonl(results_dir / "raw.jsonl")

    summary = aggregate(rows)
    benchmarks = sorted({r["benchmark"] for r in summary})
    # ... (rest of function unchanged)
```

- [ ] **Step 7.4: Update `main()` in `plots.py` to accept `--sources`**

Replace the existing `main()`:

```python
def main() -> int:
    import argparse
    p = argparse.ArgumentParser()
    p.add_argument("results_dir", type=Path)
    p.add_argument("--sources", nargs="*", type=Path, default=None,
                   help="extra bundle dirs to merge (cross-experiment plots)")
    args = p.parse_args()
    render_all_plots(args.results_dir, sources=args.sources)
    print(f"Rendered plots to {args.results_dir}/plots/")
    return 0
```

- [ ] **Step 7.5: Run tests**

```bash
pytest perf_harness/tests/test_plots.py -v
```
Expected: PASS.

- [ ] **Step 7.6: Commit**

```bash
git add perf_harness/plots.py perf_harness/tests/test_plots.py
git commit -m "perf_harness: plots accept multiple source bundles + arch-mismatch guard"
```

---

### Task 8: `make opt-variants` target in 7 C Makefiles

**Files (modify each):**
- `c-luindex/Makefile`, `c-lusearch/Makefile`, `c-sunflow/Makefile`,
  `c-xalan/Makefile`, `c-h2/Makefile`, `c-graphchi/Makefile`, `c-biojava/Makefile`,
  `c-zxing/Makefile`, `c-pmd/Makefile`

The shape of the target is identical for every benchmark; only the source list and link flags differ. Use the per-Makefile existing variables (`SRCS`, `CFLAGS_BASE`, `LDFLAGS`).

- [ ] **Step 8.1: Add `opt-variants` target to `c-lusearch/Makefile`**

Append at the bottom of `c-lusearch/Makefile`:

```makefile
# ---------------------------------------------------------------------------
# Opt-level × allocator × ASan variants for perf_harness.
# Default binaries (./lusearch, ./lusearch_mimalloc, ./lusearch_jemalloc) are
# kept by the existing rules; this target adds the explicit O0/O1/O3 crosses
# plus ASan binaries.
# ---------------------------------------------------------------------------

OPT_LEVELS = O0 O1 O2 O3
OPT_BINS_GLIBC    = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_glibc)
OPT_BINS_MIMALLOC = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_mimalloc)
OPT_BINS_JEMALLOC = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_jemalloc)
ASAN_PERF_BINS    = $(foreach o,$(OPT_LEVELS),lusearch_$(o)_asan)
ASAN_CORRECTNESS  = lusearch_asan_correctness

OPT_BINS = $(OPT_BINS_GLIBC) \
           $(if $(filter yes,$(HAS_MIMALLOC)),$(OPT_BINS_MIMALLOC)) \
           $(if $(filter yes,$(HAS_JEMALLOC)),$(OPT_BINS_JEMALLOC)) \
           $(ASAN_PERF_BINS) $(ASAN_CORRECTNESS)

.PHONY: opt-variants
opt-variants: $(OPT_BINS)
	@echo "Built opt variants for lusearch: $(words $(OPT_BINS)) binaries"

# Pattern: lusearch_O<N>_glibc
lusearch_O%_glibc: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS)

lusearch_O%_mimalloc: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) $(shell pkg-config --cflags mimalloc) -o $@ $(SRCS) $(shell pkg-config --libs mimalloc) $(LDFLAGS)

lusearch_O%_jemalloc: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -Wall $(ICU_CFLAGS) $(shell pkg-config --cflags jemalloc) -o $@ $(SRCS) $(shell pkg-config --libs jemalloc) $(LDFLAGS)

# ASan perf-axis: same opt level as the cell, plain glibc, fsanitize=address
lusearch_O%_asan: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O$* -fsanitize=address -fno-omit-frame-pointer -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

# ASan correctness: -O1 -g, slower but better diagnostics
lusearch_asan_correctness: $(SRCS) lusearch.h
	$(CC) -std=c11 -D_GNU_SOURCE -O1 -g -fsanitize=address -fno-omit-frame-pointer -Wall $(ICU_CFLAGS) -o $@ $(SRCS) $(LDFLAGS) -fsanitize=address

clean-opt-variants:
	rm -f $(OPT_BINS)
```

Also append `clean-opt-variants` to the existing `clean:` target's recipe:

```makefile
clean: clean-opt-variants
	rm -f $(OBJS) $(TARGET) $(TESTS) lusearch_tcmalloc lusearch_mimalloc lusearch_jemalloc
```

- [ ] **Step 8.2: Sanity-build on macOS for one variant (smoke)**

```bash
cd c-lusearch && make lusearch_O0_glibc 2>&1 | tail -5
test -x lusearch_O0_glibc && echo "OK"
make clean-opt-variants
cd ..
```
Expected: file exists, `OK` printed.

- [ ] **Step 8.3: Replicate identical block in 8 other Makefiles**

For each of `c-luindex`, `c-sunflow`, `c-xalan`, `c-h2`, `c-graphchi`, `c-biojava`, `c-zxing`, `c-pmd`: copy the block above; replace `lusearch` with the benchmark name and adjust the `SRCS`/`LDFLAGS` references to match what's already in that Makefile. Each Makefile already has its own `HAS_MIMALLOC`/`HAS_JEMALLOC` detection.

For `c-pmd`: it currently has only `allocator_variants: [glibc]` in YAML — same Makefile pattern still applies, mimalloc/jemalloc lines just become no-ops (their `HAS_*` evaluates to empty).

- [ ] **Step 8.4: Smoke-build one variant for each Makefile (still macOS)**

```bash
for d in c-luindex c-lusearch c-sunflow c-xalan c-h2 c-graphchi c-biojava c-zxing c-pmd; do
  echo "=== $d ==="
  (cd "$d" && make ${d#c-}_O0_glibc 2>&1 | tail -3)
done
```
Expected: each one ends with `OK`-equivalent output (no make errors).

- [ ] **Step 8.5: Commit**

```bash
git add c-*/Makefile
git commit -m "c-benchmarks: add opt-variants make target across all 9 Makefiles"
```

---

### Task 9: `scripts/build_all_variants.sh` orchestrator

The orchestrator also builds cpp-port allocator variants (no opt-level sweep
for cpp). The cpp-* benchmark entries in `benchmarks.yaml` already declare
their allocators; Step 9.1 below builds them with `make` (cpp-biojava) and
the existing per-allocator scripts (cpp-lusearch).

**Files:**
- Create: `scripts/build_all_variants.sh`

- [ ] **Step 9.1: Write the script**

Create `scripts/build_all_variants.sh` (executable):

```bash
#!/usr/bin/env bash
# Build opt × allocator × ASan variants for all C benchmark ports.
# Idempotent: re-running only rebuilds what's missing.
set -uo pipefail

BENCHMARKS=(c-luindex c-lusearch c-sunflow c-xalan c-h2 c-graphchi c-biojava c-zxing c-pmd)
OPTS=(O0 O1 O2 O3)
ALLOCS=(glibc mimalloc jemalloc)

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

failures=()
for b in "${BENCHMARKS[@]}"; do
  echo "=== building variants for $b ==="
  if ! (cd "$b" && make opt-variants); then
    failures+=("$b")
  fi
done

# Inventory expected vs present.
echo
echo "=== variant inventory ==="
missing=0
for b in "${BENCHMARKS[@]}"; do
  name="${b#c-}"
  for opt in "${OPTS[@]}"; do
    for alloc in "${ALLOCS[@]}"; do
      f="$b/${name}_${opt}_${alloc}"
      [[ -x "$f" ]] || { echo "MISSING $f"; ((missing++)); }
    done
    f="$b/${name}_${opt}_asan"
    [[ -x "$f" ]] || { echo "MISSING $f"; ((missing++)); }
  done
  f="$b/${name}_asan_correctness"
  [[ -x "$f" ]] || { echo "MISSING $f"; ((missing++)); }
done

# Equivalence tests on -O3 (catches miscompiles).
echo
echo "=== running equivalence tests on -O3 (excluding zxing/pmd which lack one) ==="
TEST_BENCHES=(c-luindex c-lusearch c-sunflow c-xalan c-h2 c-graphchi c-biojava)
for b in "${TEST_BENCHES[@]}"; do
  name="${b#c-}"
  test_file="$b/test_${name}_equivalence.py"
  if [[ -f "$test_file" ]]; then
    BINARY="./${name}_O3_glibc" pytest "$test_file" -v -x --tb=short || \
      failures+=("$b@O3-equivalence")
  fi
done

if (( missing > 0 )); then
  echo
  echo "WARN: $missing binaries missing"
fi
if (( ${#failures[@]} > 0 )); then
  echo
  echo "FAIL: ${#failures[@]} build/test failures: ${failures[*]}"
  exit 1
fi
echo "ALL OK"
```

```bash
chmod +x scripts/build_all_variants.sh
```

Note: most existing equivalence tests don't read a `BINARY` env var. Step 9.2 audits this.

- [ ] **Step 9.2: Audit equivalence tests for binary path**

```bash
grep -n 'subprocess\|Popen\|run\|check_call' c-*/test_*_equivalence.py | head -50
```
Expected: each test invokes a hardcoded binary. The opt-3 binary check needs each test file to honor `BINARY` env var.

- [ ] **Step 9.3: For each `test_*_equivalence.py` that uses a hardcoded binary, accept env override**

For each hardcoded `./<name>` invocation, change it to:

```python
import os
BINARY = os.environ.get("BINARY", "./<name>")
```

Apply this minimally — just enough so the build orchestrator's per-port test invocation works. Don't refactor anything else.

- [ ] **Step 9.4: Smoke test on macOS (no perf, no benchmarks-built)**

```bash
./scripts/build_all_variants.sh 2>&1 | tail -30
```
Expected: many MISSING lines on macOS where mimalloc/jemalloc not installed; equivalence test step may fail because data isn't there. That's OK — this script's real run is on the remote. We just want non-syntax errors.

- [ ] **Step 9.5: Commit**

```bash
git add scripts/build_all_variants.sh c-*/test_*_equivalence.py
git commit -m "scripts: build_all_variants.sh orchestrator for opt × alloc × asan"
```

---

## Phase B — Remote execution

After all Phase A commits land, push and execute on the remote.

### Task 10: Push branch + remote bring-up

- [ ] **Step 10.1: Push branch**

```bash
git push origin feat/c-fop
```

- [ ] **Step 10.2: SSH to remote and pull**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && git fetch && git checkout feat/c-fop && git pull'
```

If the directory doesn't exist: clone first. **STOP and ask the user** what path/user they want — don't create one unprompted.

- [ ] **Step 10.3: Verify dependencies**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && ./install_deps.sh --check'
```
If missing: `./install_deps.sh --mimalloc --jemalloc --maven --java --dacapo` (or whatever's missing).

- [ ] **Step 10.4: Sysctl + perf access**

```bash
ssh ubuntu@54.175.13.237 'sudo sysctl -w kernel.perf_event_paranoid=1'
ssh ubuntu@54.175.13.237 'lscpu | head -15'
```
Capture `lscpu` output; record CPU model + architecture.

- [ ] **Step 10.5: Build all variants**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && ./scripts/build_all_variants.sh' 2>&1 | tee /tmp/build_log.txt
```
Expected: ends with `ALL OK`. If MISSING lines appear, investigate before proceeding.

- [ ] **Step 10.6: Tag the build**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && git rev-parse HEAD'
```
Save SHA for inclusion in run_info.

---

### Task 11: ASan correctness pass

- [ ] **Step 11.1: Run correctness pass**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.run_harness \
    --asan-correctness-only \
    --size default \
    --benchmarks luindex,lusearch,sunflow,xalan,h2,graphchi,biojava \
    --c-allocators glibc \
    --opt-levels O1 \
    --output-dir perf_harness/results/2026-04-26-phase1/asan-correctness'
```

- [ ] **Step 11.2: Inspect failures**

```bash
ssh ubuntu@54.175.13.237 'cat ~/revisit_quantifying_gc/benchmarks/perf_harness/results/2026-04-26-phase1/asan-correctness/failures.log'
```
Expected: empty. If any benchmark fails, **STOP** — fix the bug before running the perf sweep. Report back to user.

---

### Task 12: C perf sweep (336 cells)

- [ ] **Step 12.1: Run main C sweep**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.run_harness \
    --size default \
    --trials 3 \
    --benchmarks luindex,lusearch,sunflow,xalan,h2,graphchi,biojava \
    --c-allocators glibc,mimalloc,jemalloc \
    --opt-levels O0,O1,O2,O3 \
    --with-asan \
    --java-configs "" \
    --cpu 0 \
    --output-dir perf_harness/results/2026-04-26-phase1/c-perf' \
  2>&1 | tee /tmp/c_perf_log.txt
```

- [ ] **Step 12.2: Verify run count**

```bash
ssh ubuntu@54.175.13.237 'wc -l ~/revisit_quantifying_gc/benchmarks/perf_harness/results/2026-04-26-phase1/c-perf/raw.jsonl'
```
Expected: ~336 lines (7 benchmarks × 16 cells × 3 trials = 336). Allow modest skips per logged failures.

- [ ] **Step 12.3: Aggregate**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.aggregate perf_harness/results/2026-04-26-phase1/c-perf'
```

---

### Task 13: Java xalan + h2 minheap probe + heap sweep

- [ ] **Step 13.1: Probe minheap for xalan**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.minheap_probe xalan --size default --gc g1 --lo 32 --hi 4096'
```
Capture the value (call it `M_XALAN`).

- [ ] **Step 13.2: Probe minheap for h2**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.minheap_probe h2 --size default --gc g1 --lo 256 --hi 8192'
```
Capture the value (call it `M_H2`).

- [ ] **Step 13.3: Compute heap-sweep size lists**

For each, compute multipliers `[1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]` × probed minheap, rounded to nearest 16 MiB. Record both lists in `run_info.txt` and as the `--java-heap-sizes` argument.

Concretely (Python):

```python
mults = [1.0, 1.25, 1.5, 2.0, 3.0, 4.0, 6.0]
sizes = [f"{int(round(m * M / 16.0)) * 16}m" for m in mults]
",".join(sizes)
```

- [ ] **Step 13.4: Run heap sweep for xalan**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.run_harness \
    --size default --trials 3 \
    --benchmarks xalan \
    --c-allocators "" \
    --java-configs g1,parallel,zgc,serial \
    --java-heap-sizes <M_XALAN_LIST> \
    --output-dir perf_harness/results/2026-04-26-phase1/java-xalan-h2-xalan'
```

- [ ] **Step 13.5: Run heap sweep for h2**

Same as 13.4 but `--benchmarks h2 --java-heap-sizes <M_H2_LIST>` and output dir `java-xalan-h2-h2`.

- [ ] **Step 13.6: Merge xalan + h2 bundles**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks/perf_harness/results/2026-04-26-phase1 && \
  mkdir -p java-xalan-h2 && \
  cat java-xalan-h2-xalan/raw.jsonl java-xalan-h2-h2/raw.jsonl > java-xalan-h2/raw.jsonl && \
  cp java-xalan-h2-xalan/run_info.txt java-xalan-h2/run_info.txt'
```

---

### Task 14: Aggregate + plot all six plot families

- [ ] **Step 14.1: Locate cached prior bundle**

```bash
ssh ubuntu@54.175.13.237 'ls -td ~/revisit_quantifying_gc/benchmarks/perf_harness/results/* | head -5'
```
Identify the most recent prior bundle that has Java data for the 5 unchanged benchmarks. Record its path as `<PRIOR>`.

- [ ] **Step 14.2: Run aggregate + plots**

```bash
ssh ubuntu@54.175.13.237 'cd ~/revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.plots perf_harness/results/2026-04-26-phase1/c-perf \
    --sources \
      perf_harness/results/2026-04-26-phase1/c-perf \
      perf_harness/results/2026-04-26-phase1/java-xalan-h2 \
      <PRIOR>'
```

If the arch-mismatch guard trips: stop, report to user. Two options to offer:
  (a) re-run the 5 unchanged Java benchmarks on the new host (Phase 1.5),
  (b) restrict plots to xalan + h2 + all C ports.

- [ ] **Step 14.3: Verify all six plot families**

```bash
ssh ubuntu@54.175.13.237 'ls perf_harness/results/2026-04-26-phase1/c-perf/plots/'
ssh ubuntu@54.175.13.237 'ls perf_harness/results/2026-04-26-phase1/c-perf/plots/lusearch/'
```
Expected files:
- `plots/allocator_deepdive.png`
- `plots/asan_overhead.png`
- `plots/<bench>/exec_time_by_opt.png` (×7)
- `plots/<bench>/heap_sweep.png` (×7 — wall time, raw)
- `plots/<bench>/heap_sweep_normalized.png` (×7 — wall time, normalized to c-glibc)
- `plots/<bench>/heap_sweep_dacapo_normalized.png` (×7 — H&B-faithful, DaCapo iter time)
- existing `overview_*.png`, per-bench bars, RSS plots

- [ ] **Step 14.4: Pull plots to local for review**

```bash
mkdir -p /tmp/phase1-plots
scp -r ubuntu@54.175.13.237:~/revisit_quantifying_gc/benchmarks/perf_harness/results/2026-04-26-phase1/c-perf/plots /tmp/phase1-plots/
```

- [ ] **Step 14.5: Final report**

Generate a 1-page summary: which (benchmark, opt, allocator) cells succeeded vs failed, ASan correctness pass result, minheap values measured for xalan/h2, and anything notable in the plots. Hand to user.

---

## Self-review

**Spec coverage check:**
- ✓ §3.1 C perf sweep — Tasks 1–9 (code), 12 (run).
- ✓ §3.2 ASan correctness — Tasks 4 (mode), 11 (run).
- ✓ §3.3 Java xalan/h2 with re-discovered minheap — Tasks 5 (code), 13 (run).
- ✓ §4 code changes — Tasks 1–9.
- ✓ §5 results layout — Tasks 11/12/13 use the per-experiment subdirs.
- ✓ §6 plotting (6 families) — Tasks 6 (4 new incl. H&B-normalized), 7 (multi-bundle for heap sweep), 14 (run).
- ✓ §7 sync plan — Task 10.
- ✓ §9 acceptance — Task 14.3 verifies plots; binary inventory in Task 10.5; ASan check in Task 11; cell counts in Task 12.2.
- ✓ §10 risks — Task 9 runs equivalence tests at -O3; Task 14 hits the arch-mismatch guard explicitly.

**Placeholder scan:**
- `<M_XALAN>`, `<M_H2>`, `<PRIOR>` are concrete runtime values captured in earlier steps, used in later steps. They are call-site bindings, not placeholders in the plan-failure sense — each is preceded by a step that captures the value and an instruction to "Capture the value (call it `M_XALAN`)."
- `<M_XALAN_LIST>` in 13.4 likewise is computed in 13.3.
- No "TBD", "implement later", "appropriate error handling", or unspecified-test patterns.

**Type/method consistency:**
- `build_c_command` keyword args `(allocator, size, opt_level, asan, asan_correctness)` consistent across Task 2 (definition), Task 3 (call site).
- `_binary_exists` keyword args match `build_c_command`.
- `render_all_plots(results_dir, sources=...)` consistent in Task 7 definition + Task 6 tests + Task 14 invocation.
- Binary-naming convention `<bench>_<opt>_<alloc>` / `<bench>_<opt>_asan` / `<bench>_asan_correctness` used identically in Task 2, 3, 8, and 12.

No issues found.
