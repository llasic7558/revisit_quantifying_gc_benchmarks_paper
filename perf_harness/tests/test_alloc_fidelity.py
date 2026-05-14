from __future__ import annotations

import math

from perf_harness.alloc_fidelity import (
    classify_ratio,
    compute_row,
    AllocRatioRow,
)
from perf_harness.alloc_parsers import (
    JavaAllocProfile, CAllocProfile, SizeHistogram,
)


def test_classify_ratio_matched_band():
    assert classify_ratio(1.0) == "matched"
    assert classify_ratio(0.5) == "matched"
    assert classify_ratio(2.0) == "matched"
    assert classify_ratio(1.9) == "matched"


def test_classify_ratio_noted_band():
    assert classify_ratio(2.001) == "noted"
    assert classify_ratio(5.0) == "noted"
    assert classify_ratio(0.4) == "noted"
    assert classify_ratio(0.2) == "noted"


def test_classify_ratio_flagged_band():
    assert classify_ratio(5.001) == "flagged"
    assert classify_ratio(60.0) == "flagged"
    assert classify_ratio(0.1) == "flagged"


def test_compute_row_exact_mode_worst_dimension_wins_verdict():
    java = JavaAllocProfile(
        benchmark="xalan", size="default", mode="exact",
        host="c6g.metal", jdk_version="21.0.2",
        capture_wall_seconds=120.0,
        total_alloc_count=14_328_192, total_alloc_bytes=1_247_835_648,
        peak_heap_bytes=187_654_321, gc_count=30,
        size_histogram=SizeHistogram(8_765_432, 3_456_789, 1_234_567, 654_321, 217_083),
        top_types_by_bytes=[], jfr_gc_bytes_agreement=1.01, jfr_drop_events=0,
    )
    c = CAllocProfile(
        benchmark="xalan", size="default",
        total_alloc_count=9_234_567, total_alloc_bytes=582_345_678,
        size_histogram=SizeHistogram(4_567_890, 2_222_221, 864_308, 286_419, 293_729),
        peak_rss_bytes=3_145_728,
    )
    row = compute_row(java, c)
    assert math.isclose(row.count_ratio, 14_328_192 / 9_234_567, rel_tol=1e-6)
    assert math.isclose(row.byte_ratio, 1_247_835_648 / 582_345_678, rel_tol=1e-6)
    assert math.isclose(row.rss_ratio, 187_654_321 / 3_145_728, rel_tol=1e-6)
    # count ~1.55x matched; bytes ~2.14x noted; rss ~60x flagged
    assert row.count_verdict == "matched"
    assert row.byte_verdict == "noted"
    assert row.rss_verdict == "flagged"
    assert row.overall_verdict == "flagged"
    assert "RSS" in row.verdict_suffix


def test_compute_row_aggregate_mode_no_count_ratio():
    java = JavaAllocProfile(
        benchmark="biojava", size="default", mode="aggregate",
        host="c6g.metal", jdk_version="21.0.2",
        capture_wall_seconds=24.1,
        total_alloc_count=None, total_alloc_bytes=412_345_678,
        peak_heap_bytes=178_945_612, gc_count=23,
        size_histogram=None, top_types_by_bytes=None,
        jfr_gc_bytes_agreement=None, jfr_drop_events=None,
    )
    c = CAllocProfile(
        benchmark="biojava", size="default",
        total_alloc_count=182_345, total_alloc_bytes=340_123_456,
        size_histogram=SizeHistogram(0, 0, 0, 0, 0),
        peak_rss_bytes=178_945_612,
    )
    row = compute_row(java, c)
    assert row.count_ratio is None
    assert row.count_verdict is None
    assert math.isclose(row.byte_ratio, 412_345_678 / 340_123_456, rel_tol=1e-6)
    assert row.byte_verdict == "matched"  # ~1.21x
    assert row.overall_verdict == "matched"


from perf_harness.alloc_fidelity import (
    jfr_gc_cross_check,
    determinism_check,
    SanityGateFailure,
)


def test_jfr_gc_cross_check_passes_within_5pct():
    assert jfr_gc_cross_check(jfr_bytes=1_000_000, gc_bytes=1_040_000) is None
    assert jfr_gc_cross_check(jfr_bytes=1_000_000, gc_bytes=960_000) is None


def test_jfr_gc_cross_check_fails_beyond_5pct():
    fail = jfr_gc_cross_check(jfr_bytes=1_000_000, gc_bytes=1_060_000)
    assert isinstance(fail, SanityGateFailure)
    assert "agreement" in fail.reason.lower()


def test_determinism_check_passes_within_1pct():
    assert determinism_check(run_a_bytes=1_000_000, run_b_bytes=1_005_000) is None


def test_determinism_check_fails_beyond_1pct():
    fail = determinism_check(run_a_bytes=1_000_000, run_b_bytes=1_020_000)
    assert isinstance(fail, SanityGateFailure)
    assert "determinism" in fail.reason.lower()


from perf_harness.alloc_fidelity import render_scorecard_table, render_fidelity_block


def test_render_scorecard_row_exact_mode():
    # Reuse the xalan row from the earlier test
    java = JavaAllocProfile(
        benchmark="xalan", size="default", mode="exact",
        host="c6g.metal", jdk_version="21.0.2",
        capture_wall_seconds=120.0,
        total_alloc_count=14_328_192, total_alloc_bytes=1_247_835_648,
        peak_heap_bytes=187_654_321, gc_count=30,
        size_histogram=SizeHistogram(8_765_432, 3_456_789, 1_234_567, 654_321, 217_083),
        top_types_by_bytes=[], jfr_gc_bytes_agreement=1.01, jfr_drop_events=0,
    )
    c = CAllocProfile(
        benchmark="xalan", size="default",
        total_alloc_count=9_234_567, total_alloc_bytes=582_345_678,
        size_histogram=SizeHistogram(4_567_890, 2_222_221, 864_308, 286_419, 293_729),
        peak_rss_bytes=3_145_728,
    )
    row = compute_row(java, c)
    table = render_scorecard_table([row])
    assert "c-xalan" in table
    assert "exact" in table
    assert "flagged" in table  # RSS flag
    assert "1.55" in table or "1.55×" in table  # count ratio


def test_render_fidelity_block_exact_has_size_distribution():
    java = JavaAllocProfile(
        benchmark="xalan", size="default", mode="exact",
        host="c6g.metal", jdk_version="21.0.2",
        capture_wall_seconds=120.0,
        total_alloc_count=14_328_192, total_alloc_bytes=1_247_835_648,
        peak_heap_bytes=187_654_321, gc_count=30,
        size_histogram=SizeHistogram(8_765_432, 3_456_789, 1_234_567, 654_321, 217_083),
        top_types_by_bytes=[
            {"class": "java.lang.String", "count": 3_421_567, "bytes": 287_654_321},
        ],
        jfr_gc_bytes_agreement=1.01, jfr_drop_events=0,
    )
    c = CAllocProfile(
        benchmark="xalan", size="default",
        total_alloc_count=9_234_567, total_alloc_bytes=582_345_678,
        size_histogram=SizeHistogram(4_567_890, 2_222_221, 864_308, 286_419, 293_729),
        peak_rss_bytes=3_145_728,
    )
    row = compute_row(java, c)
    block = render_fidelity_block(row)
    assert "Allocation Pressure" in block
    assert "Size distribution" in block
    assert "java.lang.String" in block


def test_render_fidelity_block_aggregate_is_terse():
    java = JavaAllocProfile(
        benchmark="biojava", size="default", mode="aggregate",
        host="c6g.metal", jdk_version="21.0.2", capture_wall_seconds=24.1,
        total_alloc_count=None, total_alloc_bytes=412_345_678,
        peak_heap_bytes=178_945_612, gc_count=23,
        size_histogram=None, top_types_by_bytes=None,
        jfr_gc_bytes_agreement=None, jfr_drop_events=None,
    )
    c = CAllocProfile(
        benchmark="biojava", size="default",
        total_alloc_count=182_345, total_alloc_bytes=340_123_456,
        size_histogram=SizeHistogram(0, 0, 0, 0, 0),
        peak_rss_bytes=178_945_612,
    )
    row = compute_row(java, c)
    block = render_fidelity_block(row)
    assert "Allocation Pressure" in block
    assert "Size distribution" not in block  # aggregate mode has no histogram
    assert "matched" in block
