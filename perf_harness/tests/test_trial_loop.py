"""Tests for the multi-trial executor."""
import pytest

from perf_harness.runner import RunResult
from perf_harness.trial_loop import run_trials, median_mad


def _ok_result(wall: float) -> RunResult:
    return RunResult(
        command=["x"], cwd=".", exit_code=0, status="ok", wall_seconds=wall
    )


def test_run_trials_collects_all_results():
    results = run_trials(
        run_one=lambda: _ok_result(1.0),
        n_trials=5,
        keep_first=False,
        warmup_pass=False,
    )
    assert len(results) == 5


def test_run_trials_marks_dropped_first():
    counter = iter([10.0, 1.0, 1.0, 1.0, 1.0])
    results = run_trials(
        run_one=lambda: _ok_result(next(counter)),
        n_trials=5,
        keep_first=False,
        warmup_pass=False,
    )
    assert results[0].dropped is True
    assert all(r.dropped is False for r in results[1:])


def test_keep_first_disables_drop():
    counter = iter([10.0, 1.0, 1.0])
    results = run_trials(
        run_one=lambda: _ok_result(next(counter)),
        n_trials=3,
        keep_first=True,
        warmup_pass=False,
    )
    assert all(r.dropped is False for r in results)


def test_n_trials_one_keeps_the_only_trial():
    results = run_trials(
        run_one=lambda: _ok_result(1.0),
        n_trials=1,
        keep_first=False,
        warmup_pass=False,
    )
    assert len(results) == 1
    assert results[0].dropped is False


def test_median_mad_basic():
    med, mad = median_mad([1.0, 2.0, 3.0, 4.0, 5.0])
    assert med == 3.0
    assert mad == 1.0


def test_median_mad_handles_none_values():
    med, mad = median_mad([1.0, None, 3.0, None, 5.0])
    assert med == 3.0
    assert mad == 2.0


def test_median_mad_all_none_returns_none():
    med, mad = median_mad([None, None])
    assert med is None and mad is None


def test_run_trials_continues_on_crash():
    sequence = [
        _ok_result(1.0),
        RunResult(command=["x"], cwd=".", exit_code=1, status="crashed", wall_seconds=0.5),
        _ok_result(1.0),
    ]
    iterator = iter(sequence)
    results = run_trials(
        run_one=lambda: next(iterator),
        n_trials=3,
        keep_first=True,
        warmup_pass=False,
    )
    assert len(results) == 3
    assert results[1].status == "crashed"


def test_run_trials_warmup_pass_calls_extra_run():
    """Warmup pass discards the result and calls run_one N+1 times total."""
    call_count = 0

    def counting_run():
        nonlocal call_count
        call_count += 1
        return _ok_result(1.0)

    results = run_trials(
        run_one=counting_run,
        n_trials=3,
        keep_first=True,
        warmup_pass=True,
    )
    assert len(results) == 3  # only the measured trials returned
    assert call_count == 4    # 1 warmup + 3 measured


def test_run_trials_invalid_n_raises():
    with pytest.raises(ValueError, match="n_trials must be >= 1"):
        run_trials(run_one=lambda: _ok_result(1.0), n_trials=0, keep_first=False, warmup_pass=False)
