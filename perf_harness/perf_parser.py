"""Parse `perf stat -x,` machine-readable CSV output.

Format per perf-stat(1):
  <value>,<unit>,<event>,<run-time-ns>,<pct-running>,<derived>,<derived-unit>

Special values:
  <not supported>  — counter unavailable on this CPU
  <not counted>    — perf chose not to schedule this event (multiplexing failure)
"""
from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class PerfMetric:
    value: float | int | None  # None if <not supported> / <not counted>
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
        if len(cells) < 5:  # need at least: value, unit, event, runtime_ns, pct_running
            continue
        raw_value, unit, event = cells[0], cells[1], cells[2]
        _runtime_ns, pct_str = cells[3], cells[4]
        if raw_value in ("<not supported>", "<not counted>"):
            value: float | int | None = None
        else:
            try:
                fvalue = float(raw_value)
                value = int(fvalue) if fvalue.is_integer() else fvalue
            except ValueError:
                continue
        try:
            pct = float(pct_str) if pct_str else 0.0
        except ValueError:
            pct = 0.0
        metrics[event] = PerfMetric(value=value, unit=unit, pct_running=pct)
    return metrics


def task_clock_seconds(metrics: dict[str, PerfMetric]) -> float | None:
    """Convert task-clock (msec) to seconds. None if missing."""
    m = metrics.get("task-clock")
    if m is None or m.value is None:
        return None
    return m.value / 1000.0
