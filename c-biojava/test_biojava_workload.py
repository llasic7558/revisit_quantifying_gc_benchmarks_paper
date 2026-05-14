"""Workload sanity: --alloc-stats shows expected allocation footprint.

Catches regressions where TRACKED_MALLOC accounting drops out silently.
"""

import pathlib
import re
import subprocess

ROOT = pathlib.Path(__file__).parent
BIN  = ROOT / "biojava"


def _run_with_stats(size):
    r = subprocess.run(
        [str(BIN), "-s", size, "-o", "scratch/wl.out", "--alloc-stats"],
        cwd=ROOT, capture_output=True, text=True, check=True,
    )
    return r.stderr


def test_small_has_allocations():
    out = _run_with_stats("small")
    m = re.search(r"alloc_count=(\d+)\s+alloc_bytes=(\d+)\s+free_count=(\d+)", out)
    assert m, f"no alloc line in stderr:\n{out}"
    ac, ab, fc = int(m[1]), int(m[2]), int(m[3])
    # Reader reuses per-sequence name+residues buffers, so allocation count is
    # small (only buffer-growth events). This is expected: BioJava in contrast
    # allocates fresh String / LinkedHashMap per record, which is the
    # measurement gap the study captures.
    assert ac > 0,            f"alloc_count is zero: {ac}"
    assert ab > 0,            f"alloc_bytes is zero: {ab}"
    # No long-lived allocations should leak past shutdown except a few globals.
    assert abs(ac - fc) < 16, f"alloc/free mismatch: {ac} vs {fc}"


def test_bucket_histogram_nonempty():
    out = _run_with_stats("small")
    nonzero = sum(1 for m in re.finditer(r"bucket\s+\S+:\s+(\d+)", out) if int(m[1]) > 0)
    assert nonzero >= 1, f"no nonzero buckets in stats"
