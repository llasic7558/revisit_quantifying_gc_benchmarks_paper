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
    assert lus.c.pin_cpu is False
    assert isinstance(lus.java, JavaSpec)
    assert lus.java.dacapo_name == "lusearch"
    assert lus.java.warmup_iterations == {"small": 1}
    assert lus.java.oracle_csv == "../oracles/lusearch_{size}_liveness.csv"


def test_filter_by_tag_keeps_matching(fixtures_dir: Path):
    specs = load_registry(fixtures_dir / "benchmarks_test.yaml")
    core = filter_by_tag(specs, "core")
    assert len(core) == 2
    assert filter_by_tag(specs, "nonexistent") == []


def test_load_registry_rejects_missing_required_field(tmp_path: Path):
    bad = tmp_path / "bad.yaml"
    bad.write_text("- name: foo\n  tags: [core]\n")  # no c, no java
    with pytest.raises(ValueError, match=r"'foo'"):
        load_registry(bad)


def test_load_registry_rejects_empty_file(tmp_path: Path):
    bad = tmp_path / "empty.yaml"
    bad.write_text("")
    with pytest.raises(ValueError, match="empty"):
        load_registry(bad)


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
    assert specs[0].c.pin_cpu is False


def test_cspec_parses_pin_cpu(tmp_path):
    yaml_text = """
- name: bench
  tags: [core]
  description: ""
  c:
    cwd: c-bench
    binary: ./bench
    args: []
    pin_cpu: true
    allocator_variants: [glibc]
    expected_seconds: {small: 1}
  java:
    dacapo_name: bench
    warmup_iterations: {small: 1}
    expected_seconds: {small: 1}
"""
    p = tmp_path / "r.yaml"
    p.write_text(yaml_text)
    specs = load_registry(p)
    assert specs[0].c.pin_cpu is True
