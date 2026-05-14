"""Tests for the minheap binary-search probe."""
import pytest
from perf_harness.minheap_probe import binary_search_minheap, _run_dacapo
from perf_harness.registry import BenchmarkSpec, CSpec, JavaSpec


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


def test_run_dacapo_uses_registry_java_command(monkeypatch):
    """Probe command must match run_harness Java construction, including dacapo_args."""
    captured = {}

    class Completed:
        returncode = 0
        stdout = b"===== DaCapo chopin lusearch PASSED in 1000 msec ====="
        stderr = b""

    def fake_run(cmd, capture_output, timeout):
        captured["cmd"] = cmd
        captured["capture_output"] = capture_output
        captured["timeout"] = timeout
        return Completed()

    monkeypatch.setattr("subprocess.run", fake_run)
    spec = BenchmarkSpec(
        name="lusearch",
        tags=["core"],
        description="",
        c=CSpec(cwd=".", binary="./x", args=[], allocator_variants=["glibc"],
                expected_seconds={"default": 1}),
        java=JavaSpec(
            dacapo_name="lusearch",
            warmup_iterations={"default": 3},
            expected_seconds={"default": 1},
            dacapo_args=["-t", "1"],
        ),
    )

    assert _run_dacapo(
        spec=spec,
        java="/usr/bin/java",
        jar="dacapo.jar",
        gc="g1",
        size="default",
        mb=64,
        java_iters=1,
        cpu=None,
    )

    assert captured["cmd"] == [
        "/usr/bin/java",
        "-XX:+UseG1GC",
        "-Xms64m",
        "-Xmx64m",
        "-jar",
        "dacapo.jar",
        "-s",
        "default",
        "-n",
        "1",
        "--no-validation",
        "-t",
        "1",
        "lusearch",
    ]


def test_run_dacapo_rejects_zero_exit_oome(monkeypatch):
    class Completed:
        returncode = 0
        stdout = b""
        stderr = b"Exception in thread \"Thread-1\" java.lang.OutOfMemoryError: Java heap space"

    def fake_run(cmd, capture_output, timeout):
        return Completed()

    monkeypatch.setattr("subprocess.run", fake_run)
    spec = BenchmarkSpec(
        name="sunflow",
        tags=["core"],
        description="",
        c=CSpec(cwd=".", binary="./x", args=[], allocator_variants=["glibc"],
                expected_seconds={"default": 1}),
        java=JavaSpec(
            dacapo_name="sunflow",
            warmup_iterations={"default": 1},
            expected_seconds={"default": 1},
        ),
    )

    assert not _run_dacapo(
        spec=spec,
        java="/usr/bin/java",
        jar="dacapo.jar",
        gc="zgc",
        size="default",
        mb=19,
        java_iters=1,
        cpu=None,
    )
