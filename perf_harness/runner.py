"""Run a benchmark subprocess with perf wrapping, taskset pinning, RSS polling, and timeout.

The perf and pin prefixes are injected so this module is testable without perf
or taskset (macOS unit tests pass empty lists).
"""
from __future__ import annotations

import os
import subprocess
import tempfile
import time
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path

from perf_harness.perf_parser import parse_perf_csv, task_clock_seconds, PerfMetric
from perf_harness.rss_poller import RssPoller, downsample, _default_reader


@dataclass
class RunResult:
    command: list[str]
    cwd: str
    exit_code: int | None
    status: str  # "ok", "crashed", "timeout"
    wall_seconds: float
    dropped: bool = False
    perf_metrics: dict[str, PerfMetric] = field(default_factory=dict)
    perf_task_clock_seconds: float | None = None
    peak_rss_kb: int | None = None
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
            "dropped": self.dropped,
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
    """Execute one benchmark run. Returns a RunResult regardless of success."""
    perf_csv_path: str | None = None
    full_argv = list(perf_prefix)
    if perf_prefix:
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
            encoding="utf-8",
            errors="replace",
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

    # When perf/taskset wrappers are present, proc.pid is the wrapper — not
    # the actual benchmark.  Enable descendant tracking so we capture the
    # benchmark's RSS instead of perf-stat's ~9 MB working set.
    has_wrappers = bool(perf_prefix or cpu_pin_prefix)
    poller = RssPoller(
        pid=proc.pid,
        interval_ms=rss_interval_ms,
        read_status=rss_read_status,
        track_descendants=has_wrappers,
    )
    poller.start()

    status = "ok"
    stdout = ""
    stderr = ""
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
