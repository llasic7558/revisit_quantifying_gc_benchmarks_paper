# benchmarks/conftest.py
"""Shared pytest infrastructure for benchmark equivalence test suites."""
import hashlib
import json
import re
import subprocess
import math
from datetime import datetime, timezone
from pathlib import Path

import pytest


# ── Pytest CLI flags ──────────────────────────────────────────────────────────

def pytest_addoption(parser):
    parser.addoption(
        "--regenerate", action="store_true", default=False,
        help="Re-run Java reference tools to refresh golden files",
    )
    parser.addoption(
        "--full", action="store_true", default=False,
        help="Run full query set for lusearch (default: first 10 query files)",
    )
    parser.addoption(
        "--no-save-outputs", action="store_true", default=False,
        help="Skip writing to test_outputs/ directories",
    )


@pytest.fixture(scope="session")
def regenerate(request):
    return request.config.getoption("--regenerate")


@pytest.fixture(scope="session")
def full_queries(request):
    return request.config.getoption("--full")


@pytest.fixture(scope="session")
def save_outputs(request):
    return not request.config.getoption("--no-save-outputs")


# ── Path resolution ───────────────────────────────────────────────────────────

BENCHMARKS_DIR = Path(__file__).parent
DACAPO_JAR = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin.jar"
DACAPO_DATA = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "dat"
DACAPO_LUCENE_JARS = BENCHMARKS_DIR / "dacapo-23.11-MR2-chopin" / "jar" / "lib" / "lucene"


@pytest.fixture(scope="session")
def dacapo_jar():
    if not DACAPO_JAR.exists():
        pytest.skip(f"DaCapo JAR not found: {DACAPO_JAR}")
    return DACAPO_JAR


@pytest.fixture(scope="session")
def benchmarks_dir():
    return BENCHMARKS_DIR


# ── Java helpers ──────────────────────────────────────────────────────────────

def compile_java(src_path, classpath=None, outdir=None):
    """Compile a Java source file. Returns path to .class directory."""
    src = Path(src_path)
    if outdir is None:
        outdir = src.parent
    cmd = ["javac"]
    if classpath:
        cmd += ["-cp", classpath]
    cmd += ["-d", str(outdir), str(src)]
    result = subprocess.run(cmd, capture_output=True, text=True)
    if result.returncode != 0:
        raise RuntimeError(f"javac failed:\n{result.stderr}")
    return outdir


def run_java(classpath, main_class, args=None, cwd=None):
    """Run a Java class. Returns (stdout, stderr)."""
    cmd = ["java", "-cp", classpath, main_class]
    if args:
        cmd += args
    result = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd)
    if result.returncode != 0:
        raise RuntimeError(f"java {main_class} failed (exit {result.returncode}):\n{result.stderr}")
    return result.stdout, result.stderr


# ── TSV loading ───────────────────────────────────────────────────────────────

def load_tsv(path, has_header=True):
    """Parse a TSV file into a list of dicts (if header) or list of lists."""
    rows = []
    with open(path) as f:
        lines = f.read().strip().split("\n")
    if not lines:
        return rows
    if has_header:
        header = lines[0].split("\t")
        for line in lines[1:]:
            fields = line.split("\t")
            row = {}
            for i, name in enumerate(header):
                row[name] = fields[i] if i < len(fields) else ""
            rows.append(row)
    else:
        for line in lines:
            rows.append(line.split("\t"))
    return rows


# ── File hashing ──────────────────────────────────────────────────────────────

def sha256_file(path):
    """Return hex SHA256 of a file."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(8192), b""):
            h.update(chunk)
    return h.hexdigest()


# ── Metadata helpers ──────────────────────────────────────────────────────────

def write_metadata(golden_dir, extra=None):
    """Write golden/metadata.json with timestamp and java version."""
    meta = {
        "generated_at": datetime.now(timezone.utc).isoformat(),
        "java_version": _get_java_version(),
    }
    if extra:
        meta.update(extra)
    golden_dir.mkdir(parents=True, exist_ok=True)
    with open(golden_dir / "metadata.json", "w") as f:
        json.dump(meta, f, indent=2)


def _get_java_version():
    try:
        result = subprocess.run(["java", "-version"], capture_output=True, text=True)
        return result.stderr.strip().split("\n")[0]
    except Exception:
        return "unknown"


# ── PPM image utilities ───────────────────────────────────────────────────────

def parse_ppm(path):
    """Parse a P6 PPM file. Returns (width, height, pixels) where pixels is bytes."""
    with open(path, "rb") as f:
        magic = f.readline().strip()
        if magic != b"P6":
            raise ValueError(f"Not a P6 PPM: {magic}")
        # Skip comments
        line = f.readline()
        while line.startswith(b"#"):
            line = f.readline()
        w, h = map(int, line.split())
        maxval = int(f.readline().strip())
        if maxval != 255:
            raise ValueError(f"Unsupported maxval: {maxval}")
        pixels = f.read()
    expected = w * h * 3
    if len(pixels) != expected:
        raise ValueError(f"PPM size mismatch: got {len(pixels)}, expected {expected}")
    return w, h, pixels


def pixel_agreement(ppm_a, ppm_b, tolerance=1):
    """Compare two PPM pixel buffers. Returns fraction of pixels within tolerance."""
    if len(ppm_a) != len(ppm_b):
        return 0.0
    total_pixels = len(ppm_a) // 3
    matching = 0
    for i in range(total_pixels):
        r_ok = abs(ppm_a[3 * i] - ppm_b[3 * i]) <= tolerance
        g_ok = abs(ppm_a[3 * i + 1] - ppm_b[3 * i + 1]) <= tolerance
        b_ok = abs(ppm_a[3 * i + 2] - ppm_b[3 * i + 2]) <= tolerance
        if r_ok and g_ok and b_ok:
            matching += 1
    return matching / total_pixels


def psnr(ppm_a, ppm_b):
    """Calculate PSNR between two pixel buffers. Returns float dB (inf if identical)."""
    if len(ppm_a) != len(ppm_b):
        return 0.0
    n = len(ppm_a)
    mse = sum((a - b) ** 2 for a, b in zip(ppm_a, ppm_b)) / n
    if mse == 0:
        return float("inf")
    return 10.0 * math.log10(255.0 ** 2 / mse)


def write_diff_ppm(path, w, h, ppm_a, ppm_b, scale=10):
    """Write a PPM showing per-pixel absolute differences, scaled for visibility."""
    diff = bytearray(w * h * 3)
    for i in range(len(diff)):
        d = abs(ppm_a[i] - ppm_b[i]) * scale
        diff[i] = min(d, 255)
    with open(path, "wb") as f:
        f.write(f"P6\n{w} {h}\n255\n".encode())
        f.write(bytes(diff))


def count_color_clusters(pixels, w, h, grid=4):
    """Count distinct color clusters by quantizing into grid^3 color buckets."""
    bucket_size = 256 // grid
    seen = set()
    for i in range(w * h):
        r = pixels[3 * i] // bucket_size
        g = pixels[3 * i + 1] // bucket_size
        b = pixels[3 * i + 2] // bucket_size
        seen.add((r, g, b))
    return len(seen)


# ── HTML comparison utilities ─────────────────────────────────────────────────

def extract_tags(html_text):
    """Extract all HTML/XML tag names from text. Returns list of lowercase tag names."""
    return [m.group(2).lower() for m in re.finditer(r"<(/?)([a-zA-Z][a-zA-Z0-9]*)", html_text)]


def extract_text_content(html_text):
    """Strip all tags, return just text content (normalized whitespace)."""
    text = re.sub(r"<[^>]+>", " ", html_text)
    return re.sub(r"\s+", " ", text).strip()


def normalize_html(html_text):
    """Normalize HTML for comparison: collapse whitespace, lowercase tags."""
    text = re.sub(r">\s+<", "> <", html_text)
    text = re.sub(r"\s+", " ", text)
    return text.strip()


def text_overlap(text_a, text_b):
    """Word-level overlap between two text strings. Returns fraction."""
    words_a = set(text_a.lower().split())
    words_b = set(text_b.lower().split())
    if not words_a and not words_b:
        return 1.0
    if not words_a or not words_b:
        return 0.0
    common = words_a & words_b
    denom = max(len(words_a), len(words_b))
    return len(common) / denom


# ── Rank correlation ──────────────────────────────────────────────────────────

def kendall_tau(list_a, list_b):
    """Kendall tau-b rank correlation for two lists of the same items.
    Items must be comparable. Returns float in [-1, 1]."""
    common = [x for x in list_a if x in list_b]
    if len(common) < 2:
        return 1.0  # trivially correlated
    rank_a = {v: i for i, v in enumerate(list_a) if v in common}
    rank_b = {v: i for i, v in enumerate(list_b) if v in common}
    items = list(rank_a.keys())
    n = len(items)
    concordant = 0
    discordant = 0
    for i in range(n):
        for j in range(i + 1, n):
            a_diff = rank_a[items[i]] - rank_a[items[j]]
            b_diff = rank_b[items[i]] - rank_b[items[j]]
            if a_diff * b_diff > 0:
                concordant += 1
            elif a_diff * b_diff < 0:
                discordant += 1
    pairs = concordant + discordant
    if pairs == 0:
        return 1.0
    return (concordant - discordant) / pairs


# ── Output saving ─────────────────────────────────────────────────────────────

def save_test_output(benchmark_dir, filename, content):
    """Write content to benchmark_dir/test_outputs/filename."""
    out_dir = Path(benchmark_dir) / "test_outputs"
    out_dir.mkdir(parents=True, exist_ok=True)
    path = out_dir / filename
    if isinstance(content, bytes):
        path.write_bytes(content)
    else:
        path.write_text(content)
    return path


def save_diff_report(benchmark_dir, filename, report_lines):
    """Write comparison report to benchmark_dir/test_outputs/filename."""
    return save_test_output(benchmark_dir, filename, "\n".join(report_lines) + "\n")


# ── Workload stats helpers ────────────────────────────────────────────────────

def load_workload_stats(path):
    """Load a workload_stats.json file. Returns dict."""
    with open(path) as f:
        return json.load(f)


def assert_counter_match(c_stats, java_stats, counter_name, tolerance=0.0, label=""):
    """Assert a single counter matches within tolerance (fractional, e.g. 0.20 = ±20%).
    tolerance=0.0 means exact match."""
    c_val = c_stats["counters"].get(counter_name, 0)
    j_val = java_stats["counters"].get(counter_name, 0)
    if tolerance == 0.0:
        assert c_val == j_val, (
            f"{label}{counter_name}: C={c_val} != Java={j_val}"
        )
    else:
        if j_val == 0:
            assert c_val == 0, f"{label}{counter_name}: Java=0 but C={c_val}"
            return
        ratio = c_val / j_val
        assert (1.0 - tolerance) <= ratio <= (1.0 + tolerance), (
            f"{label}{counter_name}: C={c_val}, Java={j_val}, ratio={ratio:.3f}, "
            f"expected within ±{tolerance*100:.0f}%"
        )


def assert_allocation_nontrivial(stats, min_allocs=1000, min_bytes=100_000):
    """Assert that allocation stats show real work was done."""
    alloc = stats.get("allocation", {})
    total_allocs = alloc.get("total_allocs", 0)
    total_bytes = alloc.get("total_bytes", 0)
    lang = stats.get("language", "?")
    assert total_allocs >= min_allocs, (
        f"{lang}: only {total_allocs} allocs (expected >= {min_allocs})"
    )
    assert total_bytes >= min_bytes, (
        f"{lang}: only {total_bytes} bytes (expected >= {min_bytes})"
    )


def assert_c_leaner_than_java(c_stats, java_stats, max_ratio=0.8):
    """Assert C allocates fewer bytes than Java (expected due to no object headers)."""
    c_bytes = c_stats.get("allocation", {}).get("total_bytes", 0)
    j_bytes = java_stats.get("allocation", {}).get("total_bytes", 0)
    if j_bytes == 0:
        return
    ratio = c_bytes / j_bytes
    assert ratio <= max_ratio, (
        f"C/Java byte ratio {ratio:.3f} > {max_ratio} "
        f"(C={c_bytes}, Java={j_bytes})"
    )


def generate_allocation_report(c_stats, java_stats, advantages):
    """Generate a human-readable allocation comparison report.
    advantages: list of strings describing C's structural advantages."""
    c_alloc = c_stats.get("allocation", {})
    j_alloc = java_stats.get("allocation", {})
    c_bytes = c_alloc.get("total_bytes", 0)
    j_bytes = j_alloc.get("total_bytes", 0)
    c_allocs = c_alloc.get("total_allocs", 0)
    j_allocs = j_alloc.get("total_allocs", 0)
    bench = c_stats.get("benchmark", "unknown")

    byte_ratio = c_bytes / j_bytes if j_bytes > 0 else 0
    alloc_ratio = c_allocs / j_allocs if j_allocs > 0 else 0

    lines = [
        f"=== Allocation Profile Comparison: {bench} ===",
        f"{'':24s} {'C':>14s} {'Java':>14s} {'Ratio':>8s}",
        f"{'Total allocations:':24s} {c_allocs:>14,d} {j_allocs:>14,d} {alloc_ratio:>7.2f}x",
        f"{'Total bytes:':24s} {c_bytes:>14,d} {j_bytes:>14,d} {byte_ratio:>7.2f}x",
    ]

    c_dist = c_alloc.get("size_distribution", {})
    j_dist = j_alloc.get("size_distribution", {})
    if c_dist:
        lines.append("")
        lines.append("Size distribution (C):")
        for bucket, count in sorted(c_dist.items()):
            pct = count / c_allocs * 100 if c_allocs > 0 else 0
            lines.append(f"  {bucket:>10s}: {count:>12,d} ({pct:5.1f}%)")
    if j_dist:
        lines.append("")
        lines.append("Size distribution (Java):")
        for bucket, count in sorted(j_dist.items()):
            pct = count / j_allocs * 100 if j_allocs > 0 else 0
            lines.append(f"  {bucket:>10s}: {count:>12,d} ({pct:5.1f}%)")

    if advantages:
        lines.append("")
        lines.append("C Structural Advantages:")
        for adv in advantages:
            lines.append(f"  - {adv}")

    c_counters = c_stats.get("counters", {})
    j_counters = java_stats.get("counters", {})
    if c_counters and j_counters:
        lines.append("")
        lines.append("Operation Counters:")
        all_keys = sorted(set(c_counters.keys()) | set(j_counters.keys()))
        for key in all_keys:
            c_v = c_counters.get(key, 0)
            j_v = j_counters.get(key, 0)
            ratio = c_v / j_v if j_v > 0 else 0
            lines.append(f"  {key:30s}: C={c_v:>12,d}  Java={j_v:>12,d}  ratio={ratio:.3f}")

    return lines
