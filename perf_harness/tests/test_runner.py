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
