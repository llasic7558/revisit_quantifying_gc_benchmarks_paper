from __future__ import annotations

import json
from pathlib import Path

from perf_harness.alloc_parsers import JavaAllocProfile, CAllocProfile, SizeHistogram
from perf_harness.alloc_parsers import parse_jfr_json


FIXTURES = Path(__file__).parent / "fixtures" / "alloc_fidelity"


def test_java_profile_exact_mode_has_histogram_and_types():
    p = JavaAllocProfile(
        benchmark="xalan",
        size="default",
        mode="exact",
        host="c6g.metal",
        jdk_version="21.0.2",
        capture_wall_seconds=120.5,
        total_alloc_count=14_328_192,
        total_alloc_bytes=1_247_835_648,
        peak_heap_bytes=187_654_321,
        size_histogram=SizeHistogram(
            le_16=8_765_432, r17_64=3_456_789, r65_256=1_234_567,
            r257_1024=654_321, gt_1024=217_083,
        ),
        top_types_by_bytes=[
            {"class": "java.lang.String", "count": 3_421_567, "bytes": 287_654_321},
        ],
        gc_count=42,
        jfr_gc_bytes_agreement=1.01,
        jfr_drop_events=0,
    )
    assert p.total_alloc_bytes == 1_247_835_648
    assert p.size_histogram.le_16 == 8_765_432
    assert p.top_types_by_bytes[0]["class"] == "java.lang.String"
    j = p.to_json()
    assert j["size_histogram"]["17_64"] == 3_456_789
    assert j["size_histogram"]["le_16"] == 8_765_432


def test_java_profile_aggregate_mode_has_no_histogram():
    p = JavaAllocProfile(
        benchmark="biojava",
        size="default",
        mode="aggregate",
        host="c6g.metal",
        jdk_version="21.0.2",
        capture_wall_seconds=24.1,
        total_alloc_count=None,
        total_alloc_bytes=412_345_678,
        peak_heap_bytes=178_945_612,
        size_histogram=None,
        top_types_by_bytes=None,
        gc_count=23,
        jfr_gc_bytes_agreement=None,
        jfr_drop_events=None,
    )
    assert p.mode == "aggregate"
    assert p.size_histogram is None
    assert p.total_alloc_count is None
    j = p.to_json()
    assert j["size_histogram"] is None


def test_c_profile_shape():
    c = CAllocProfile(
        benchmark="xalan",
        size="default",
        total_alloc_count=9_234_567,
        total_alloc_bytes=582_345_678,
        size_histogram=SizeHistogram(
            le_16=4_567_890, r17_64=2_222_221, r65_256=864_308,
            r257_1024=286_419, gt_1024=12_345,
        ),
        peak_rss_bytes=3_145_728,
    )
    assert c.total_alloc_bytes == 582_345_678
    j = c.to_json()
    assert j["size_histogram"]["17_64"] == 2_222_221
    assert j["size_histogram"]["gt_1024"] == 12_345


def test_parse_jfr_json_aggregates_counts_and_bytes():
    text = (FIXTURES / "jfr_sample.json").read_text()
    result = parse_jfr_json(text)
    assert result.total_count == 10
    assert result.total_bytes == 8192


def test_parse_jfr_json_buckets_by_size():
    text = (FIXTURES / "jfr_sample.json").read_text()
    result = parse_jfr_json(text)
    h = result.histogram
    assert h.le_16 == 2
    assert h.r17_64 == 2
    assert h.r65_256 == 2
    assert h.r257_1024 == 2
    assert h.gt_1024 == 2


def test_parse_jfr_json_top_types_by_bytes_descending():
    text = (FIXTURES / "jfr_sample.json").read_text()
    result = parse_jfr_json(text)
    top = result.top_types_by_bytes(n=3)
    assert [t["class"] for t in top] == ["org.dom.Element", "java.util.HashMap$Node", "[C"]
    assert top[0]["bytes"] == 6144
    assert top[0]["count"] == 2


from perf_harness.alloc_parsers import parse_gc_log


def test_parse_gc_log_counts_bytes_between_events():
    text = (FIXTURES / "gc_log_sample.txt").read_text()
    result = parse_gc_log(text)
    assert result.gc_count == 3
    assert result.total_alloc_bytes == 370 * 1024 * 1024
    assert result.peak_heap_bytes == 170 * 1024 * 1024


def test_parse_gc_log_empty_returns_zero():
    result = parse_gc_log("")
    assert result.gc_count == 0
    assert result.total_alloc_bytes == 0
    assert result.peak_heap_bytes == 0


from perf_harness.alloc_parsers import parse_c_alloc_stats


def test_parse_c_alloc_stats_xalan_style_with_histogram():
    text = (FIXTURES / "alloc_stats_xalan.txt").read_text()
    result = parse_c_alloc_stats(text)
    assert result.total_alloc_count == 9234567
    assert result.total_alloc_bytes == 582345678
    assert result.size_histogram is not None
    assert result.size_histogram.le_16 == 4567890
    assert result.size_histogram.r17_64 == 2222221
    assert result.size_histogram.r65_256 == 864308
    assert result.size_histogram.r257_1024 == 286419
    assert result.size_histogram.gt_1024 == 293729
    assert result.tracker_peak_bytes is None  # xalan doesn't print tracker peak


def test_parse_c_alloc_stats_biojava_style_no_histogram():
    text = (FIXTURES / "alloc_stats_biojava.txt").read_text()
    result = parse_c_alloc_stats(text)
    assert result.total_alloc_count == 182345
    assert result.total_alloc_bytes == 340123456
    assert result.size_histogram is None
    assert result.tracker_peak_bytes is None  # biojava format has no peak field


def test_parse_c_alloc_stats_graphchi_style_atomic_tracker():
    text = "alloc_track: 182345 allocs, 340123456 bytes total, 182340 frees, 178945612 peak bytes\n"
    result = parse_c_alloc_stats(text)
    assert result.total_alloc_count == 182345
    assert result.total_alloc_bytes == 340123456
    assert result.size_histogram is None
    assert result.tracker_peak_bytes == 178945612
