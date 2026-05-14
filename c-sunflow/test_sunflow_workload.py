# benchmarks/c-sunflow/test_sunflow_workload.py
"""Workload equivalence tests: C sunflow vs Java sunflow operation counts and allocation profiles."""
import subprocess
from pathlib import Path

import pytest

import sys
sys.path.insert(0, str(Path(__file__).parent.parent))
from conftest import (
    compile_java, run_java, load_workload_stats, write_metadata,
    assert_counter_match, assert_allocation_nontrivial, assert_c_leaner_than_java,
    generate_allocation_report, save_diff_report,
)

BENCHMARK_DIR = Path(__file__).parent
SUNFLOW_BIN = BENCHMARK_DIR / "sunflow"
GOLDEN_DIR = BENCHMARK_DIR / "golden"
RESOLUTION = 32

C_ADVANTAGES = [
    "Vec3 and Ray are stack-allocated (zero heap allocs vs ~1.2M in Java)",
    "HitRecord on stack vs heap-allocated in Java",
    "BVH nodes in flat array vs Java linked objects",
    "Framebuffer: single malloc(w*h*3) vs Java BufferedImage arrays",
    "No object headers on any math types (saves 16 bytes each)",
]


def _ensure_c_binary():
    if not SUNFLOW_BIN.exists():
        subprocess.run(["make", "-C", str(BENCHMARK_DIR)], check=True, capture_output=True)
    if not SUNFLOW_BIN.exists():
        pytest.skip("C sunflow binary not found")


def _generate_java_stats():
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    src = BENCHMARK_DIR / "JavaSunflow.java"
    compile_java(src, outdir=BENCHMARK_DIR)
    run_java(str(BENCHMARK_DIR), "JavaSunflow", [
        str(RESOLUTION), str(RESOLUTION),
        str(GOLDEN_DIR / f"render_{RESOLUTION}x{RESOLUTION}.ppm"),
        str(GOLDEN_DIR / "workload_stats.json"),
    ])


def _run_c_stats(tmp_path):
    _ensure_c_binary()
    stats_path = tmp_path / "workload_stats.json"
    subprocess.run(
        [str(SUNFLOW_BIN), "-s", "small",
         "--output", str(tmp_path / "render.ppm"),
         "--workload-stats", str(stats_path)],
        check=True, capture_output=True, cwd=str(BENCHMARK_DIR),
    )
    return stats_path


@pytest.fixture(scope="module")
def java_stats(regenerate):
    if regenerate:
        _generate_java_stats()
    stats_path = GOLDEN_DIR / "workload_stats.json"
    if not stats_path.exists():
        pytest.skip("Java stats not found. Run with --regenerate")
    return load_workload_stats(stats_path)


@pytest.fixture(scope="module")
def c_stats(tmp_path_factory):
    tmp = tmp_path_factory.mktemp("c_sunflow_workload")
    return load_workload_stats(_run_c_stats(tmp))


@pytest.fixture(scope="module")
def workload_report(c_stats, java_stats, save_outputs):
    report = generate_allocation_report(c_stats, java_stats, C_ADVANTAGES)
    if save_outputs:
        save_diff_report(BENCHMARK_DIR, "workload_report.txt", report)
    return report


# ── Workload tests ────────────────────────────────────────────────────────────

def test_workload_rays_cast(c_stats, java_stats):
    """Both cast the same number of rays (same scene, same algorithm)."""
    assert_counter_match(c_stats, java_stats, "rays_cast", tolerance=0.0)


def test_workload_ray_triangle_tests(c_stats, java_stats):
    """Same number of ray-triangle intersection tests."""
    assert_counter_match(c_stats, java_stats, "ray_triangle_tests", tolerance=0.0)


def test_workload_ray_sphere_tests(c_stats, java_stats):
    """Same number of ray-sphere intersection tests."""
    assert_counter_match(c_stats, java_stats, "ray_sphere_tests", tolerance=0.0)


def test_workload_pixels_shaded(c_stats, java_stats):
    """Same number of pixels shaded."""
    assert_counter_match(c_stats, java_stats, "pixels_shaded", tolerance=0.0)


def test_workload_bvh_traversed(c_stats, java_stats):
    """Same number of BVH nodes traversed."""
    assert_counter_match(c_stats, java_stats, "bvh_nodes_traversed", tolerance=0.0)


# ── Allocation tests ─────────────────────────────────────────────────────────

def test_allocation_c_minimal(c_stats):
    """C has minimal heap allocation (Vec3/Ray on stack)."""
    c_allocs = c_stats["allocation"]["total_allocs"]
    assert c_allocs < 100, f"C has {c_allocs} allocs (expected < 100, Vec3/Ray should be on stack)"


def test_allocation_java_substantial(java_stats):
    """Java has substantial allocation (Vec3/Ray on heap)."""
    j_allocs = java_stats["allocation"]["total_allocs"]
    assert j_allocs > 100_000, f"Java has only {j_allocs} allocs (expected > 100K)"


def test_allocation_c_leaner(c_stats, java_stats):
    """C allocates dramatically fewer bytes (stack vs heap for math types)."""
    assert_c_leaner_than_java(c_stats, java_stats, max_ratio=0.05)


def test_allocation_report_generated(workload_report):
    """Workload report generated with content."""
    assert len(workload_report) > 5
    assert any("Allocation" in line for line in workload_report)
