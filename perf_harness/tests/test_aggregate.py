"""Tests for the aggregator (JSONL → summary CSV)."""
import csv
from pathlib import Path

import pytest

from perf_harness.aggregate import (
    load_jsonl,
    aggregate,
    write_summary_csv,
)


def test_load_jsonl(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    assert len(rows) == 5
    assert rows[0]["benchmark"] == "lusearch"


def test_aggregate_skips_dropped_trials(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    glibc = [r for r in summary if r["benchmark"] == "lusearch" and r["config"] == "c-glibc" and r["metric"] == "wall_seconds"][0]
    assert glibc["n_trials"] == 2  # trial 0 was dropped
    assert abs(glibc["median"] - 0.049) < 1e-6


def test_aggregate_extracts_perf_metric(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    cycles = [r for r in summary if r["benchmark"] == "lusearch" and r["config"] == "c-glibc" and r["metric"] == "perf.cycles"][0]
    assert cycles["n_trials"] == 2
    assert cycles["median"] == 142500000.0  # median of 140M, 145M


def test_aggregate_includes_peak_rss(fixtures_dir: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    rss = [r for r in summary if r["benchmark"] == "lusearch" and r["config"] == "c-glibc" and r["metric"] == "peak_rss_kb"][0]
    assert rss["median"] == 8125.0  # median of 8100, 8150


def test_aggregate_skips_hidden_java_oome():
    rows = [
        {
            "benchmark": "sunflow",
            "config": "java-zgc-Xmx19m",
            "lang": "java",
            "status": "ok",
            "dropped": False,
            "wall_seconds": 1.0,
            "stderr_tail": "Exception in thread \"Thread-1\" java.lang.OutOfMemoryError: Java heap space",
        },
        {
            "benchmark": "sunflow",
            "config": "java-g1-Xmx90m",
            "lang": "java",
            "status": "ok",
            "dropped": False,
            "wall_seconds": 127.0,
            "stderr_tail": "===== DaCapo chopin sunflow PASSED in 127000 msec =====",
        },
    ]
    summary = aggregate(rows)
    configs = {r["config"] for r in summary}
    assert "java-zgc-Xmx19m" not in configs
    assert "java-g1-Xmx90m" in configs


def test_write_summary_csv(fixtures_dir: Path, tmp_path: Path):
    rows = load_jsonl(fixtures_dir / "sample_raw.jsonl")
    summary = aggregate(rows)
    out = tmp_path / "summary.csv"
    write_summary_csv(summary, out)
    with open(out) as f:
        reader = csv.DictReader(f)
        rows_out = list(reader)
    assert len(rows_out) > 0
    assert "benchmark" in rows_out[0]
    assert "metric" in rows_out[0]
    assert "median" in rows_out[0]
    assert "mad" in rows_out[0]
