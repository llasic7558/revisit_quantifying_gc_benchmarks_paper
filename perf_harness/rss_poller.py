"""Poll /proc/<pid>/status VmRSS in a background thread.

The reader is injected so the poller is testable on platforms without /proc.

When ``track_descendants=True`` the poller walks the process tree via
``/proc/<pid>/task/<pid>/children`` and reports the **max** VmRSS among the
root PID and all descendants.  This is needed when the measured process is
launched inside a wrapper chain (e.g. ``perf stat -- taskset -c 0 ./bench``)
so that we capture the benchmark's RSS instead of the wrapper's.
"""
from __future__ import annotations

import re
import threading
import time
from collections.abc import Callable


VMRSS_RE = re.compile(r"VmRSS:\s+(\d+)\s*kB")


def parse_vmrss_kb(status_text: str) -> int | None:
    m = VMRSS_RE.search(status_text)
    return int(m.group(1)) if m else None


def _default_reader(pid: int) -> str:
    try:
        with open(f"/proc/{pid}/status") as f:
            return f.read()
    except (FileNotFoundError, ProcessLookupError, PermissionError):
        return ""


def _find_descendant_pids(pid: int) -> list[int]:
    """Return all descendant PIDs by walking /proc/<pid>/task/<pid>/children."""
    result: list[int] = []
    try:
        with open(f"/proc/{pid}/task/{pid}/children") as f:
            children = [int(x) for x in f.read().split()]
    except (FileNotFoundError, ProcessLookupError, PermissionError,
            ValueError, OSError):
        return result
    result.extend(children)
    for child in children:
        result.extend(_find_descendant_pids(child))
    return result


class RssPoller:
    def __init__(
        self,
        pid: int,
        interval_ms: int = 20,
        read_status: Callable[[int], str] = _default_reader,
        track_descendants: bool = False,
    ):
        self._pid = pid
        self._interval = interval_ms / 1000.0
        self._read = read_status
        self._track_descendants = track_descendants
        self._stop = threading.Event()
        self._thread: threading.Thread | None = None
        self._samples: list[tuple[int, int]] = []  # (monotonic_ns, rss_kb)
        self._lock = threading.Lock()

    def start(self) -> None:
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def _run(self) -> None:
        while not self._stop.is_set():
            if self._track_descendants:
                rss = self._read_tree_rss()
            else:
                text = self._read(self._pid)
                if not text:
                    break
                rss = parse_vmrss_kb(text)
            if rss is not None:
                with self._lock:
                    self._samples.append((time.monotonic_ns(), rss))
            self._stop.wait(self._interval)

    def _read_tree_rss(self) -> int | None:
        """Return max VmRSS across this PID and all descendants."""
        pids = [self._pid] + _find_descendant_pids(self._pid)
        max_rss: int | None = None
        for pid in pids:
            text = self._read(pid)
            if not text:
                continue
            rss = parse_vmrss_kb(text)
            if rss is not None and (max_rss is None or rss > max_rss):
                max_rss = rss
        return max_rss

    def stop(self) -> None:
        self._stop.set()
        if self._thread:
            self._thread.join(timeout=1.0)

    def samples(self) -> list[tuple[int, int]]:
        with self._lock:
            return list(self._samples)

    def peak_rss_kb(self) -> int | None:
        with self._lock:
            return max((rss for _t, rss in self._samples), default=None)


def downsample(
    samples: list[tuple[int, int]], max_points: int = 100
) -> list[tuple[int, int]]:
    if max_points <= 0:
        return []
    if len(samples) <= max_points:
        return list(samples)
    step = len(samples) / max_points
    out: list[tuple[int, int]] = []
    for i in range(max_points):
        idx = int(i * step)
        out.append(samples[idx])
    if len(out) >= 2:
        out[-1] = samples[-1]
    return out
