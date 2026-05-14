"""Tests for perf stat -x, CSV parser."""
import pytest

from perf_harness.perf_parser import parse_perf_csv, PerfMetric, task_clock_seconds


def test_parses_basic_csv(fixture_text):
    text = fixture_text("sample_perf_csv.txt")
    metrics = parse_perf_csv(text)
    assert "task-clock" in metrics
    assert "cycles" in metrics
    assert "cache-misses" in metrics
    assert metrics["task-clock"].value == 1234.56
    assert metrics["task-clock"].unit == "msec"
    assert metrics["cycles"].value == 4500000000
    assert metrics["cycles"].unit == ""


def test_task_clock_seconds_helper(fixture_text):
    text = fixture_text("sample_perf_csv.txt")
    metrics = parse_perf_csv(text)
    assert task_clock_seconds(metrics) == pytest.approx(1.23456)


def test_unsupported_and_not_counted_become_none(fixture_text):
    text = fixture_text("sample_perf_csv_with_unsupported.txt")
    metrics = parse_perf_csv(text)
    assert metrics["LLC-loads"].value is None
    assert metrics["LLC-load-misses"].value is None
    assert metrics["cycles"].value == 3000000000


def test_multiplexing_percentage_recorded(fixture_text):
    text = fixture_text("sample_perf_csv_with_unsupported.txt")
    metrics = parse_perf_csv(text)
    assert metrics["branch-misses"].pct_running == 50.0
    assert metrics["cycles"].pct_running == 100.0


def test_blank_lines_ignored():
    text = "\n1000,msec,task-clock,1000000000,100.00,1.000,CPUs utilized\n\n"
    metrics = parse_perf_csv(text)
    assert "task-clock" in metrics
    assert len(metrics) == 1


def test_metric_to_dict():
    m = PerfMetric(value=42, unit="", pct_running=100.0)
    d = m.to_dict()
    assert d == {"value": 42, "unit": "", "pct_running": 100.0}
