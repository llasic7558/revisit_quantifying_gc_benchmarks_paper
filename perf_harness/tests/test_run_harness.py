"""Tests for run_harness CLI flag handling and config enumeration."""
import argparse
import pytest
from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
from perf_harness.run_harness import _build_parser, _enumerate_configs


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


def test_cli_default_trials_is_five():
    args = _build_parser().parse_args([])
    assert args.trials == 5


def test_full_opt_sweep_emits_opt_alloc_labels():
    cfgs = _enumerate_configs(_spec(), _args(opt_levels="O0,O1,O2,O3"))
    c_labels = sorted(c for c, lang in cfgs if lang == "c")
    assert "c-O0-glibc" in c_labels
    assert "c-O3-jemalloc" in c_labels
    assert len([c for c in c_labels if not c.endswith("-asan")]) == 12  # 4×3


def test_full_opt_sweep_runs_explicit_O2_binary(monkeypatch, tmp_path, capsys):
    """Full opt sweeps must not fall back to stale legacy O2 binaries."""
    from perf_harness import run_harness as rh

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
    opt_levels: [O2]
    asan: false
    expected_seconds: {small: 1}
  java:
    dacapo_name: t
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
""")
    (tmp_path / "c-t").mkdir()
    (tmp_path / "c-t/t_O2_glibc").touch()
    rc = rh.main_with_argv([
        "--registry", "perf_harness/benchmarks.yaml",
        "--size", "small",
        "--trials", "1",
        "--dry-run",
        "--opt-levels", "O2,O3",
        "--java-configs", "",
        "--c-allocators", "glibc",
    ])
    out = capsys.readouterr().out
    assert rc == 0
    assert "./t_O2_glibc" in out
    assert "./t " not in out


def test_full_opt_sweep_falls_back_to_legacy_O2_binary(monkeypatch, tmp_path, capsys):
    """If only legacy O2 binaries exist, the dry run must print that exact binary."""
    from perf_harness import run_harness as rh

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
    opt_levels: [O2]
    asan: false
    expected_seconds: {small: 1}
  java:
    dacapo_name: t
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
""")
    (tmp_path / "c-t").mkdir()
    (tmp_path / "c-t/t").touch()
    rc = rh.main_with_argv([
        "--registry", "perf_harness/benchmarks.yaml",
        "--size", "small",
        "--trials", "1",
        "--dry-run",
        "--opt-levels", "O2,O3",
        "--java-configs", "",
        "--c-allocators", "glibc",
    ])
    out = capsys.readouterr().out
    assert rc == 0
    assert "./t" in out
    assert "./t_O2_glibc" not in out


def test_dry_run_omits_cpu_pin_when_registry_disables_it(monkeypatch, tmp_path, capsys):
    from perf_harness import run_harness as rh

    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(rh, "_build_perf_prefix", lambda: [])
    monkeypatch.setattr(rh, "_build_pin_prefix", lambda cpu: ["taskset", "-c", str(cpu)])
    (tmp_path / "perf_harness").mkdir()
    (tmp_path / "perf_harness/benchmarks.yaml").write_text("""
- name: t
  tags: [core]
  description: ""
  c:
    cwd: c-t
    binary: ./t
    args: []
    pin_cpu: false
    allocator_variants: [glibc]
    opt_levels: [O2]
    asan: false
    expected_seconds: {small: 1}
  java:
    dacapo_name: t
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
""")
    (tmp_path / "c-t").mkdir()
    (tmp_path / "c-t/t").touch()

    rc = rh.main_with_argv([
        "--registry", "perf_harness/benchmarks.yaml",
        "--size", "small",
        "--dry-run",
        "--java-configs", "",
        "--c-allocators", "glibc",
    ])
    out = capsys.readouterr().out
    assert rc == 0
    assert "taskset" not in out


def test_dry_run_includes_cpu_pin_when_registry_enables_it(monkeypatch, tmp_path, capsys):
    from perf_harness import run_harness as rh

    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(rh, "_build_perf_prefix", lambda: [])
    monkeypatch.setattr(rh, "_build_pin_prefix", lambda cpu: ["taskset", "-c", str(cpu)])
    (tmp_path / "perf_harness").mkdir()
    (tmp_path / "perf_harness/benchmarks.yaml").write_text("""
- name: t
  tags: [core]
  description: ""
  c:
    cwd: c-t
    binary: ./t
    args: []
    pin_cpu: true
    allocator_variants: [glibc]
    opt_levels: [O2]
    asan: false
    expected_seconds: {small: 1}
  java:
    dacapo_name: t
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
""")
    (tmp_path / "c-t").mkdir()
    (tmp_path / "c-t/t").touch()

    rc = rh.main_with_argv([
        "--registry", "perf_harness/benchmarks.yaml",
        "--size", "small",
        "--dry-run",
        "--java-configs", "",
        "--c-allocators", "glibc",
    ])
    out = capsys.readouterr().out
    assert rc == 0
    assert "taskset -c 0 ./t" in out


def test_with_asan_adds_asan_perf_cells_per_opt():
    cfgs = _enumerate_configs(_spec(), _args(opt_levels="O0,O1,O2,O3", with_asan=True))
    c_labels = [c for c, lang in cfgs if lang == "c"]
    assert sorted(c for c in c_labels if c.endswith("-asan")) == [
        "c-O0-asan", "c-O1-asan", "c-O2-asan", "c-O3-asan",
    ]


def test_asan_correctness_only_emits_single_cell_no_perf_axis():
    cfgs = _enumerate_configs(_spec(), _args(asan_correctness_only=True))
    assert cfgs == [("c-asan-correctness", "c")]


def test_asan_correctness_run_skips_perf_prefix(monkeypatch, tmp_path):
    """When --asan-correctness-only, runner is invoked without perf stat."""
    from perf_harness import run_harness as rh

    captured = {}

    def fake_run_one(argv, cwd, perf_prefix, cpu_pin_prefix, timeout_seconds, rss_interval_ms):
        captured["perf_prefix"] = list(perf_prefix)
        from perf_harness.runner import RunResult
        return RunResult(
            command=list(argv), cwd=cwd, exit_code=0, status="ok",
            wall_seconds=0.1, peak_rss_kb=1000,
            stdout_tail="", stderr_tail="", rss_curve=[], dropped=False,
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


def test_java_oome_with_zero_exit_is_marked_crashed(monkeypatch, tmp_path):
    """DaCapo can let worker-thread OOME escape while java exits 0."""
    from perf_harness import run_harness as rh
    from perf_harness.runner import RunResult

    def fake_run_one(argv, cwd, perf_prefix, cpu_pin_prefix, timeout_seconds, rss_interval_ms):
        return RunResult(
            command=list(argv),
            cwd=cwd,
            exit_code=0,
            status="ok",
            wall_seconds=0.1,
            peak_rss_kb=1000,
            stdout_tail="",
            stderr_tail="Exception in thread \"Thread-1\" java.lang.OutOfMemoryError: Java heap space",
            rss_curve=[],
            dropped=False,
        )

    monkeypatch.setattr(rh, "run_one", fake_run_one)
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
    allocator_variants: []
    opt_levels: [O2]
    asan: false
    expected_seconds: {small: 1}
  java:
    dacapo_name: t
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
""")
    rc = rh.main_with_argv([
        "--registry", "perf_harness/benchmarks.yaml",
        "--size", "small",
        "--trials", "1",
        "--keep-first",
        "--java-configs", "g1",
        "--c-allocators", "",
        "--output-dir", str(tmp_path / "out"),
    ])
    assert rc == 0
    import json
    row = json.loads((tmp_path / "out/raw.jsonl").read_text())
    assert row["status"] == "crashed"
    assert "classifying run as crashed" in row["stderr_tail"]
