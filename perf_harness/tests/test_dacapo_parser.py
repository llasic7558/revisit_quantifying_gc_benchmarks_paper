"""Tests for DaCapo stderr parser."""
from perf_harness.dacapo_parser import parse_dacapo_stderr


def test_extracts_final_iteration_time(fixture_text):
    text = fixture_text("sample_dacapo_stderr.txt")
    result = parse_dacapo_stderr(text)
    assert result.final_msec == 1598
    assert result.passed is True


def test_extracts_warmup_iterations(fixture_text):
    text = fixture_text("sample_dacapo_stderr.txt")
    result = parse_dacapo_stderr(text)
    assert result.warmup_msec == [4321, 1876, 1654, 1612]


def test_failed_run_marked():
    text = "===== DaCapo simple foo FAILED in 999 msec =====\n"
    result = parse_dacapo_stderr(text)
    assert result.passed is False
    assert result.final_msec == 999


def test_no_dacapo_lines_returns_none():
    result = parse_dacapo_stderr("random output\nnothing here\n")
    assert result.final_msec is None
    assert result.passed is None
    assert result.warmup_msec == []
