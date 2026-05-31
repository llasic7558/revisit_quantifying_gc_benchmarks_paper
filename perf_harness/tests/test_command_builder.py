"""Tests for command construction (no subprocess execution)."""
from pathlib import Path

import pytest

from perf_harness.registry import load_registry
from perf_harness.command_builder import (
    BuildContext,
    CCommandOptions,
    build_c_command,
    build_java_command,
    build_oracle_gc_command,
    c_binary_name,
    parse_c_config_label,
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
    assert "--no-validation" in cmd.argv
    n_idx = cmd.argv.index("-n")
    assert cmd.argv[n_idx + 1] == "1"  # warmup_iterations.small
    assert "lusearch" in cmd.argv  # dacapo_name


def test_build_java_command_zgc(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    cmd = build_java_command(lus, gc="zgc", size="small", ctx=_ctx())
    assert "-XX:+UseZGC" in cmd.argv
    assert "-XX:+UseG1GC" not in cmd.argv


def test_build_java_command_unknown_gc_raises(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    with pytest.raises(ValueError, match=r"unknown gc.*have"):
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


def test_build_c_command_unknown_allocator_raises(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    with pytest.raises(ValueError, match=r"allocator 'tcmalloc' not declared.*have"):
        build_c_command(lus, allocator="tcmalloc", size="small")


def test_build_oracle_gc_command_missing_oracle_csv_raises(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    sun = next(s for s in specs if s.name == "sunflow")  # fixture sunflow has no oracle_csv
    with pytest.raises(ValueError, match="no oracle_csv"):
        build_oracle_gc_command(sun, size="small", ctx=_ctx())


def test_build_java_command_unknown_size_raises(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    lus = next(s for s in specs if s.name == "lusearch")
    with pytest.raises(ValueError, match="warmup_iterations"):
        build_java_command(lus, gc="g1", size="default", ctx=_ctx())


def test_build_java_command_jvm_args():
    """Per-benchmark jvm_args appear in the command."""
    from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
    spec = BenchmarkSpec(
        name="sunflow", tags=["core"], description="test",
        c=CSpec(cwd="c-sunflow", binary="./sunflow", args=[], allocator_variants=["glibc"],
                expected_seconds={}),
        java=JavaSpec(dacapo_name="sunflow", warmup_iterations={"small": 1},
                      expected_seconds={"small": 10},
                      jvm_args=["-XX:ActiveProcessorCount=1"]),
    )
    cmd = build_java_command(spec, gc="g1", size="small", ctx=_ctx())
    assert "-XX:ActiveProcessorCount=1" in cmd.argv


def test_build_java_command_heap_size_from_spec():
    """Per-size heap_size in spec is used when no explicit heap_size arg."""
    from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
    spec = BenchmarkSpec(
        name="h2", tags=["core"], description="test",
        c=CSpec(cwd="c-h2", binary="./h2", args=[], allocator_variants=["glibc"],
                expected_seconds={}),
        java=JavaSpec(dacapo_name="h2", warmup_iterations={"default": 3},
                      expected_seconds={"default": 120},
                      heap_size={"default": "1g"}),
    )
    cmd = build_java_command(spec, gc="g1", size="default", ctx=_ctx())
    assert "-Xms1g" in cmd.argv
    assert "-Xmx1g" in cmd.argv


def test_build_java_command_explicit_heap_overrides_spec():
    """Explicit heap_size arg overrides the spec's per-size heap_size."""
    from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
    spec = BenchmarkSpec(
        name="h2", tags=["core"], description="test",
        c=CSpec(cwd="c-h2", binary="./h2", args=[], allocator_variants=["glibc"],
                expected_seconds={}),
        java=JavaSpec(dacapo_name="h2", warmup_iterations={"default": 3},
                      expected_seconds={"default": 120},
                      heap_size={"default": "1g"}),
    )
    cmd = build_java_command(spec, gc="g1", size="default", ctx=_ctx(), heap_size="2g")
    assert "-Xms2g" in cmd.argv
    assert "-Xmx2g" in cmd.argv
    assert "-Xms1g" not in cmd.argv


# ── opt × allocator × ASan binary naming tests ─────────────────────────────


def _opt_spec():
    from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec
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
    cmd = build_c_command(_opt_spec(), allocator="glibc", size="small", opt_level="O2", asan=False)
    assert cmd.argv[0] == "./lusearch"


def test_explicit_O2_glibc_uses_opt_alloc_form():
    cmd = build_c_command(
        _opt_spec(),
        allocator="glibc",
        size="small",
        opt_level="O2",
        asan=False,
        explicit_opt_binary=True,
    )
    assert cmd.argv[0] == "./lusearch_O2_glibc"


def test_explicit_O2_mimalloc_uses_opt_alloc_form():
    cmd = build_c_command(
        _opt_spec(),
        allocator="mimalloc",
        size="small",
        opt_level="O2",
        asan=False,
        explicit_opt_binary=True,
    )
    assert cmd.argv[0] == "./lusearch_O2_mimalloc"


def test_O2_mimalloc_uses_existing_alloc_suffix():
    cmd = build_c_command(_opt_spec(), allocator="mimalloc", size="small", opt_level="O2", asan=False)
    assert cmd.argv[0] == "./lusearch_mimalloc"


def test_O3_glibc_uses_opt_alloc_form():
    cmd = build_c_command(_opt_spec(), allocator="glibc", size="small", opt_level="O3", asan=False)
    assert cmd.argv[0] == "./lusearch_O3_glibc"


def test_O0_jemalloc_uses_opt_alloc_form():
    cmd = build_c_command(_opt_spec(), allocator="jemalloc", size="small", opt_level="O0", asan=False)
    assert cmd.argv[0] == "./lusearch_O0_jemalloc"


def test_asan_perf_uses_opt_asan_form():
    cmd = build_c_command(_opt_spec(), allocator="glibc", size="small", opt_level="O2", asan=True)
    assert cmd.argv[0] == "./lusearch_O2_asan"


def test_asan_correctness_uses_dedicated_binary():
    cmd = build_c_command(_opt_spec(), allocator="glibc", size="small", opt_level="O1", asan=True, asan_correctness=True)
    assert cmd.argv[0] == "./lusearch_asan_correctness"


def test_unknown_opt_level_rejected():
    with pytest.raises(ValueError, match="opt_level"):
        build_c_command(_opt_spec(), allocator="glibc", size="small", opt_level="O4", asan=False)


def test_parse_legacy_c_config_label():
    assert parse_c_config_label("c-mimalloc") == CCommandOptions(allocator="mimalloc")


def test_parse_opt_allocator_c_config_label():
    assert parse_c_config_label("c-O3-jemalloc") == CCommandOptions(
        allocator="jemalloc",
        opt_level="O3",
        explicit_opt_binary=True,
    )


def test_parse_asan_c_config_label():
    assert parse_c_config_label("c-O2-asan") == CCommandOptions(
        opt_level="O2",
        asan=True,
    )


def test_c_binary_name_matches_asan_correctness_label():
    assert c_binary_name(
        _opt_spec(),
        parse_c_config_label("c-asan-correctness"),
    ) == "./lusearch_asan_correctness"
