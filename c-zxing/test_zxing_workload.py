"""Workload comparison: allocation profiles and operation counts."""
import subprocess, json, pytest
from pathlib import Path

SCRIPT_DIR = Path(__file__).parent


def _run_stats(num_threads, filename):
    binary = SCRIPT_DIR / "zxing"
    if not binary.exists():
        subprocess.run(["make", "-C", str(SCRIPT_DIR)], check=True)
    scratch = SCRIPT_DIR / "scratch"
    scratch.mkdir(exist_ok=True)
    stats_path = scratch / filename
    subprocess.run(
        [str(binary), "-s", "small", "-t", str(num_threads), "--workload-stats", str(stats_path)],
        cwd=str(SCRIPT_DIR), check=True
    )
    with open(stats_path) as f:
        return json.load(f)


@pytest.fixture(scope="module")
def c_stats():
    return _run_stats(1, "workload_stats_t1.json")


@pytest.fixture(scope="module")
def c_stats_threaded():
    return _run_stats(4, "workload_stats_t4.json")


def test_images_processed(c_stats):
    assert c_stats["counters"]["images_processed"] == 22


def test_decode_attempts(c_stats):
    assert c_stats["counters"]["decode_attempts"] == 22


def test_decode_successes(c_stats):
    # Should decode at least 10 images
    assert c_stats["counters"]["decode_successes"] >= 10, \
        f"Only decoded {c_stats['counters']['decode_successes']}/22"


def test_allocation_nontrivial_c(c_stats):
    assert c_stats["allocation"]["total_allocs"] > 100, \
        f"Only {c_stats['allocation']['total_allocs']} allocs"
    assert c_stats["allocation"]["total_bytes"] > 10000, \
        f"Only {c_stats['allocation']['total_bytes']} bytes"


def test_allocation_frees_balanced(c_stats):
    allocs = c_stats["allocation"]["total_allocs"]
    frees = c_stats["allocation"]["total_frees"]
    assert frees == allocs, f"Memory leak: {allocs} allocs, {frees} frees"


def test_threaded_counters_match(c_stats, c_stats_threaded):
    assert c_stats["counters"] == c_stats_threaded["counters"], \
        f"Threaded counters differ: t1={c_stats['counters']}, t4={c_stats_threaded['counters']}"


def test_threaded_allocation_totals_close(c_stats, c_stats_threaded):
    for key in ["total_allocs", "total_bytes", "total_frees"]:
        base = c_stats["allocation"][key]
        threaded = c_stats_threaded["allocation"][key]
        diff = abs(base - threaded)
        ratio = diff / max(base, 1)
        assert ratio <= 0.02, \
            f"Threaded allocation stat drifted too far for {key}: t1={base}, t4={threaded}"
