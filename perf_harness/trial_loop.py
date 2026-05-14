"""Run N trials of one (benchmark, config), drop trial 0 unless --keep-first."""
from __future__ import annotations

import statistics
from collections.abc import Callable

from perf_harness.runner import RunResult


def run_trials(
    run_one: Callable[[], RunResult],
    n_trials: int,
    keep_first: bool,
    warmup_pass: bool = True,
) -> list[RunResult]:
    if n_trials < 1:
        raise ValueError(f"n_trials must be >= 1, got {n_trials}")
    if warmup_pass:
        run_one()  # discard — populates OS page cache
    results: list[RunResult] = []
    for i in range(n_trials):
        r = run_one()
        if i == 0 and n_trials > 1 and not keep_first:
            r.dropped = True
        results.append(r)
    return results


def median_mad(values: list[float | None]) -> tuple[float | None, float | None]:
    """Median and median-absolute-deviation, ignoring None entries."""
    clean = [v for v in values if v is not None]
    if not clean:
        return None, None
    med = statistics.median(clean)
    mad = statistics.median(abs(v - med) for v in clean)
    return med, mad
