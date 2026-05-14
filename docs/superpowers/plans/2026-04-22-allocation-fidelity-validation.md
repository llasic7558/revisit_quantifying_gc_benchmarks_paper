# Allocation Fidelity Validation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build reproducible tooling to capture Java and C allocation profiles for every in-scope benchmark, compute Java/C ratios, and produce a scorecard section that validates whether the C ports exert equivalent allocator pressure to Java DaCapo.

**Architecture:** Python tooling in `perf_harness/` that drives Java captures (JFR with `-XX:-UseTLAB` for exact counts, `-Xlog:gc*` for aggregate bytes) and C captures (existing `--alloc-stats` output). Pure-function parsers consume captured artifacts and emit a shared JSON schema; a report script computes ratios and renders markdown for the fidelity scorecard and per-benchmark `FIDELITY.md` files.

**Tech Stack:** Python 3.13, pytest, Java 21 (OpenJDK / Corretto on Linux host), JFR (`jfr` CLI bundled with JDK), DaCapo 23.11-MR2-chopin, existing C benchmark binaries in `c-*/`.

**Spec:** `docs/superpowers/specs/2026-04-22-allocation-fidelity-validation-design.md`

---

## File Structure

Tooling (all flat in `perf_harness/`, matching existing convention):

| File | Responsibility |
|---|---|
| `perf_harness/alloc-capture.jfc` | Custom JFR preset: `profile.jfc` + `jdk.ObjectAllocationOutsideTLAB` throttle disabled, threshold zero |
| `perf_harness/alloc_parsers.py` | Pure functions parsing `jfr print --json` output, `-Xlog:gc*` log text, and C `--alloc-stats` stdout into a common dataclass |
| `perf_harness/alloc_fidelity.py` | Ratio computation, threshold classification, sanity gates, markdown rendering |
| `perf_harness/alloc_profile.py` | CLI: capture Java + C data for one benchmark, write JSON |
| `perf_harness/alloc_fidelity_report.py` | CLI: read `results_alloc_fidelity/*.json`, emit scorecard + FIDELITY.md blocks |
| `perf_harness/tests/test_alloc_parsers.py` | Unit tests for the three parsers |
| `perf_harness/tests/test_alloc_fidelity.py` | Unit tests for ratios, thresholds, sanity gates, rendering |
| `perf_harness/tests/fixtures/alloc_fidelity/` | Synthetic fixtures (JFR-shaped JSON, sample GC log, sample `--alloc-stats` text) |
| `perf_harness/results_alloc_fidelity/` | Output JSON summaries (committed); raw `.jfr`/`.gc.log` gitignored |

Documentation (updated, not created except FIDELITY.md files that don't exist):

| File | Change |
|---|---|
| `docs/benchmark-fidelity-scorecard.md` | New section "Allocation Pressure Fidelity" with the 7-row ratio table |
| `c-xalan/FIDELITY.md` | Existing — add "Allocation Pressure" section |
| `c-lusearch/FIDELITY.md` | Create — single fidelity doc with the allocation pressure section |
| `c-luindex/VALIDATION.md` | Existing — add "Allocation Pressure" section |
| `c-sunflow/FIDELITY.md` | Create — three-line allocation pressure block |
| `c-graphchi/FIDELITY.md` | Create — three-line allocation pressure block |
| `c-biojava/FIDELITY.md` | Existing — add three-line allocation pressure block |
| `c-zxing/FIDELITY.md` | Existing — add three-line allocation pressure block |
| `.gitignore` | Add `perf_harness/results_alloc_fidelity/*.jfr` and `*.gc.log` |

---

## Task 1: JFC capture configuration

**Files:**
- Create: `perf_harness/alloc-capture.jfc`

- [ ] **Step 1: Locate the stock `profile.jfc` on the Linux host**

Run on c6g.metal: `find $(dirname $(readlink -f $(which java)))/.. -name 'profile.jfc' 2>/dev/null`

Expected: path like `/usr/lib/jvm/java-21-openjdk-arm64/lib/jfr/profile.jfc`. Copy its contents verbatim as the starting point.

- [ ] **Step 2: Write the override file**

Create `perf_harness/alloc-capture.jfc` with the full content of `profile.jfc` but with the `jdk.ObjectAllocationOutsideTLAB` event block replaced by:

```xml
<event name="jdk.ObjectAllocationOutsideTLAB">
  <setting name="enabled">true</setting>
  <setting name="stackTrace">true</setting>
  <setting name="threshold" control="allocation-profiling-enabled">0 ns</setting>
</event>
```

And the `jdk.ObjectAllocationInNewTLAB` event block replaced by:

```xml
<event name="jdk.ObjectAllocationInNewTLAB">
  <setting name="enabled">true</setting>
  <setting name="stackTrace">true</setting>
  <setting name="threshold" control="allocation-profiling-enabled">0 ns</setting>
</event>
```

Also raise `<control name="allocation-profiling-enabled" ...>` default to `true`.

- [ ] **Step 3: Verify the config is loaded**

On c6g.metal, run: `java -XX:+UnlockDiagnosticVMOptions -XX:StartFlightRecording=settings=perf_harness/alloc-capture.jfc,filename=/tmp/smoke.jfr,duration=2s -version`

Expected: no errors on stderr. `/tmp/smoke.jfr` exists. `jfr summary /tmp/smoke.jfr` lists `jdk.ObjectAllocationOutsideTLAB` as an enabled event type.

- [ ] **Step 4: Commit**

```bash
git add perf_harness/alloc-capture.jfc
git commit -m "feat(alloc-fidelity): JFR preset with unthrottled allocation events"
```

---

## Task 2: Data model for allocation profiles

**Files:**
- Create: `perf_harness/alloc_parsers.py` (dataclasses only in this task)
- Create: `perf_harness/tests/test_alloc_parsers.py`

- [ ] **Step 1: Write the failing test for model construction**

Create `perf_harness/tests/test_alloc_parsers.py`:

```python
from __future__ import annotations

from perf_harness.alloc_parsers import JavaAllocProfile, CAllocProfile, SizeHistogram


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
```

- [ ] **Step 2: Run test, verify it fails**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v
```

Expected: `ImportError` / `ModuleNotFoundError` on `perf_harness.alloc_parsers`.

- [ ] **Step 3: Create the dataclasses**

Create `perf_harness/alloc_parsers.py`:

```python
"""Parsers and data models for Java/C allocation profiles.

See docs/superpowers/specs/2026-04-22-allocation-fidelity-validation-design.md
"""
from __future__ import annotations

from dataclasses import dataclass, field, asdict
from typing import Optional


@dataclass
class SizeHistogram:
    """Bucket counts matching the spec's 5-bucket split.

    Attribute names start with 'r' for ranges that begin with a digit
    (17_64 is not a valid Python identifier).
    """
    le_16: int
    r17_64: int
    r65_256: int
    r257_1024: int
    gt_1024: int

    def to_json(self) -> dict:
        return {
            "le_16": self.le_16,
            "17_64": self.r17_64,
            "65_256": self.r65_256,
            "257_1024": self.r257_1024,
            "gt_1024": self.gt_1024,
        }


@dataclass
class JavaAllocProfile:
    benchmark: str
    size: str
    mode: str  # "exact" or "aggregate"
    host: str
    jdk_version: str
    capture_wall_seconds: float
    total_alloc_bytes: int
    peak_heap_bytes: int
    gc_count: int
    total_alloc_count: Optional[int]           # None in aggregate mode
    size_histogram: Optional[SizeHistogram]    # None in aggregate mode
    top_types_by_bytes: Optional[list[dict]]   # None in aggregate mode
    jfr_gc_bytes_agreement: Optional[float]    # None in aggregate mode
    jfr_drop_events: Optional[int]             # None in aggregate mode

    def to_json(self) -> dict:
        d = asdict(self)
        if self.size_histogram is not None:
            d["size_histogram"] = self.size_histogram.to_json()
        return d


@dataclass
class CAllocProfile:
    benchmark: str
    size: str
    total_alloc_count: int
    total_alloc_bytes: int
    size_histogram: SizeHistogram
    peak_rss_bytes: int

    def to_json(self) -> dict:
        d = asdict(self)
        d["size_histogram"] = self.size_histogram.to_json()
        return d
```

- [ ] **Step 4: Run test, verify it passes**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v
```

Expected: 3 passed.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/alloc_parsers.py perf_harness/tests/test_alloc_parsers.py
git commit -m "feat(alloc-fidelity): data models for Java and C allocation profiles"
```

---

## Task 3: JFR parser — exact Java allocation counts

**Files:**
- Modify: `perf_harness/alloc_parsers.py` (add `parse_jfr_json`)
- Modify: `perf_harness/tests/test_alloc_parsers.py` (add parser tests)
- Create: `perf_harness/tests/fixtures/alloc_fidelity/jfr_sample.json`

- [ ] **Step 1: Create the fixture**

`perf_harness/tests/fixtures/alloc_fidelity/jfr_sample.json` — a synthetic `jfr print --json` output with 10 events across a mix of object sizes and two classes. This matches the JFR JSON schema produced by JDK 21's `jfr print --json --events jdk.ObjectAllocationOutsideTLAB <file>`:

```json
{
  "recording": {
    "events": [
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.001", "eventThread": {"javaName": "main"}, "objectClass": {"name": "java.lang.String"}, "allocationSize": 16}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.002", "eventThread": {"javaName": "main"}, "objectClass": {"name": "java.lang.String"}, "allocationSize": 16}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.003", "eventThread": {"javaName": "main"}, "objectClass": {"name": "java.lang.String"}, "allocationSize": 32}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.004", "eventThread": {"javaName": "main"}, "objectClass": {"name": "[C"}, "allocationSize": 64}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.005", "eventThread": {"javaName": "main"}, "objectClass": {"name": "[C"}, "allocationSize": 128}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.006", "eventThread": {"javaName": "main"}, "objectClass": {"name": "[C"}, "allocationSize": 256}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.007", "eventThread": {"javaName": "main"}, "objectClass": {"name": "java.util.HashMap$Node"}, "allocationSize": 512}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.008", "eventThread": {"javaName": "main"}, "objectClass": {"name": "java.util.HashMap$Node"}, "allocationSize": 1024}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.009", "eventThread": {"javaName": "main"}, "objectClass": {"name": "org.dom.Element"}, "allocationSize": 2048}},
      {"type": "jdk.ObjectAllocationOutsideTLAB", "values": {"startTime": "00:00:00.010", "eventThread": {"javaName": "main"}, "objectClass": {"name": "org.dom.Element"}, "allocationSize": 4096}}
    ]
  }
}
```

Expected aggregate (verify by hand):
- Total count: 10
- Total bytes: 16+16+32+64+128+256+512+1024+2048+4096 = 8192
- le_16: 2, r17_64: 2, r65_256: 2, r257_1024: 2, gt_1024: 2
- Top by bytes: Element (6144), HashMap$Node (1536), [C (448), String (64)

- [ ] **Step 2: Write the failing test**

Append to `perf_harness/tests/test_alloc_parsers.py`:

```python
import json
from pathlib import Path

from perf_harness.alloc_parsers import parse_jfr_json


FIXTURES = Path(__file__).parent / "fixtures" / "alloc_fidelity"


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
```

- [ ] **Step 3: Run test, verify it fails**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v -k parse_jfr
```

Expected: `ImportError: cannot import name 'parse_jfr_json'`.

- [ ] **Step 4: Implement the parser**

Append to `perf_harness/alloc_parsers.py`:

```python
import json


@dataclass
class JfrParseResult:
    total_count: int
    total_bytes: int
    histogram: SizeHistogram
    _bytes_by_class: dict[str, int] = field(default_factory=dict)
    _count_by_class: dict[str, int] = field(default_factory=dict)

    def top_types_by_bytes(self, n: int = 5) -> list[dict]:
        sorted_classes = sorted(
            self._bytes_by_class.items(), key=lambda kv: kv[1], reverse=True
        )
        return [
            {"class": cls, "bytes": b, "count": self._count_by_class[cls]}
            for cls, b in sorted_classes[:n]
        ]


def _bucket_for(size: int) -> str:
    if size <= 16:
        return "le_16"
    if size <= 64:
        return "r17_64"
    if size <= 256:
        return "r65_256"
    if size <= 1024:
        return "r257_1024"
    return "gt_1024"


def parse_jfr_json(text: str) -> JfrParseResult:
    """Aggregate jdk.ObjectAllocationOutsideTLAB (and -InNewTLAB) events
    from `jfr print --json <file>` output."""
    data = json.loads(text)
    events = data.get("recording", {}).get("events", [])
    buckets = {"le_16": 0, "r17_64": 0, "r65_256": 0, "r257_1024": 0, "gt_1024": 0}
    total_count = 0
    total_bytes = 0
    bytes_by_class: dict[str, int] = {}
    count_by_class: dict[str, int] = {}
    for ev in events:
        t = ev.get("type", "")
        if t not in (
            "jdk.ObjectAllocationOutsideTLAB",
            "jdk.ObjectAllocationInNewTLAB",
        ):
            continue
        v = ev["values"]
        size = int(v["allocationSize"])
        cls = v["objectClass"]["name"]
        total_count += 1
        total_bytes += size
        buckets[_bucket_for(size)] += 1
        bytes_by_class[cls] = bytes_by_class.get(cls, 0) + size
        count_by_class[cls] = count_by_class.get(cls, 0) + 1
    return JfrParseResult(
        total_count=total_count,
        total_bytes=total_bytes,
        histogram=SizeHistogram(
            le_16=buckets["le_16"],
            r17_64=buckets["r17_64"],
            r65_256=buckets["r65_256"],
            r257_1024=buckets["r257_1024"],
            gt_1024=buckets["gt_1024"],
        ),
        _bytes_by_class=bytes_by_class,
        _count_by_class=count_by_class,
    )
```

- [ ] **Step 5: Run test, verify it passes**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v
```

Expected: all 6 tests pass.

- [ ] **Step 6: Commit**

```bash
git add perf_harness/alloc_parsers.py perf_harness/tests/test_alloc_parsers.py perf_harness/tests/fixtures/alloc_fidelity/jfr_sample.json
git commit -m "feat(alloc-fidelity): parse jfr print --json into alloc profile"
```

---

## Task 4: GC log parser — aggregate bytes allocated

**Files:**
- Modify: `perf_harness/alloc_parsers.py` (add `parse_gc_log`)
- Modify: `perf_harness/tests/test_alloc_parsers.py`
- Create: `perf_harness/tests/fixtures/alloc_fidelity/gc_log_sample.txt`

- [ ] **Step 1: Create the fixture**

`perf_harness/tests/fixtures/alloc_fidelity/gc_log_sample.txt` — real-shaped `-Xlog:gc*` output with 3 G1 pauses, each reducing heap. Values chosen so the math is trivial to verify:

```
[0.001s][info][gc,start] GC(0) Pause Young (Normal) (G1 Evacuation Pause)
[0.050s][info][gc] GC(0) Pause Young (Normal) (G1 Evacuation Pause) 100M->20M(200M) 22.500ms
[0.100s][info][gc,start] GC(1) Pause Young (Normal) (G1 Evacuation Pause)
[0.150s][info][gc] GC(1) Pause Young (Normal) (G1 Evacuation Pause) 150M->40M(200M) 25.000ms
[0.200s][info][gc,start] GC(2) Pause Young (Normal) (G1 Evacuation Pause)
[0.250s][info][gc] GC(2) Pause Young (Normal) (G1 Evacuation Pause) 170M->50M(200M) 20.100ms
[0.400s][info][gc,heap,exit] Heap at exit used 60M, capacity 200M
```

Expected:
- GC events: 3
- Bytes allocated between start and GC0: 100M (initial allocation up to first pause)
- GC0→GC1: 150M - 20M = 130M
- GC1→GC2: 170M - 40M = 130M
- GC2→exit: 60M - 50M = 10M
- Total bytes allocated: 100 + 130 + 130 + 10 = 370M = 370 * 1024 * 1024 bytes
- Peak heap (pre-GC used): 170M = 170 * 1024 * 1024

- [ ] **Step 2: Write the failing test**

Append to `perf_harness/tests/test_alloc_parsers.py`:

```python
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
```

- [ ] **Step 3: Run test, verify it fails**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v -k parse_gc_log
```

Expected: `ImportError: cannot import name 'parse_gc_log'`.

- [ ] **Step 4: Implement the parser**

Append to `perf_harness/alloc_parsers.py`:

```python
import re

# "100M->20M(200M) 22.500ms"
GC_PAUSE_RE = re.compile(
    r"\[.*\]\[info\]\[gc\] GC\((\d+)\) .*? (\d+)([KMG])->(\d+)([KMG])\(\d+[KMG]\)"
)
# "Heap at exit used 60M"
HEAP_EXIT_RE = re.compile(r"Heap at exit used (\d+)([KMG])")


@dataclass
class GcLogParseResult:
    gc_count: int
    total_alloc_bytes: int
    peak_heap_bytes: int


def _to_bytes(n: int, suffix: str) -> int:
    mult = {"K": 1024, "M": 1024 * 1024, "G": 1024 * 1024 * 1024}[suffix]
    return n * mult


def parse_gc_log(text: str) -> GcLogParseResult:
    """Sum heap increase between GC events to estimate total bytes allocated.

    For each pause event 'Npre->Npost(Ncap)', the allocation since the previous
    post-GC heap is (Npre - prev_post). Peak heap is max(Npre) across events.
    """
    events = []
    for m in GC_PAUSE_RE.finditer(text):
        pre = _to_bytes(int(m.group(2)), m.group(3))
        post = _to_bytes(int(m.group(4)), m.group(5))
        events.append((pre, post))
    if not events:
        return GcLogParseResult(gc_count=0, total_alloc_bytes=0, peak_heap_bytes=0)

    total = events[0][0]  # initial allocation up to first pause
    prev_post = events[0][1]
    peak = events[0][0]
    for pre, post in events[1:]:
        total += pre - prev_post
        peak = max(peak, pre)
        prev_post = post

    exit_match = HEAP_EXIT_RE.search(text)
    if exit_match:
        exit_used = _to_bytes(int(exit_match.group(1)), exit_match.group(2))
        total += max(0, exit_used - prev_post)

    return GcLogParseResult(
        gc_count=len(events),
        total_alloc_bytes=total,
        peak_heap_bytes=peak,
    )
```

- [ ] **Step 5: Run test, verify it passes**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v
```

Expected: all 8 tests pass.

- [ ] **Step 6: Commit**

```bash
git add perf_harness/alloc_parsers.py perf_harness/tests/test_alloc_parsers.py perf_harness/tests/fixtures/alloc_fidelity/gc_log_sample.txt
git commit -m "feat(alloc-fidelity): parse -Xlog:gc* total bytes allocated"
```

---

## Task 5: C `--alloc-stats` parser

**Files:**
- Modify: `perf_harness/alloc_parsers.py` (add `parse_c_alloc_stats`)
- Modify: `perf_harness/tests/test_alloc_parsers.py`
- Create: `perf_harness/tests/fixtures/alloc_fidelity/alloc_stats_xalan.txt`
- Create: `perf_harness/tests/fixtures/alloc_fidelity/alloc_stats_biojava.txt`

The three deep-dive benchmarks (xalan, luindex, lusearch) share an 8-bucket histogram format. Sanity-check benchmarks (sunflow, graphchi, biojava, zxing) have a simpler format without a histogram. The parser must handle both; `size_histogram` is `None` when absent.

- [ ] **Step 1: Create xalan-style fixture (8 buckets)**

`perf_harness/tests/fixtures/alloc_fidelity/alloc_stats_xalan.txt` — real format from xalan.c:300-325:

```
Summary:
  Size:       default
  Iterations: 1
  Threads:    1
  Reps:       1
  XML files:  17
  Transforms: 17
  Templates:  135
  Total time: 4.900 seconds

Allocation Statistics:
  malloc calls: 9234567
  free calls:   9234000
  total bytes:  582345678 (555.37 MB)
  Size distribution:
       0-16 bytes: 4567890 allocations
      17-32 bytes: 1111110 allocations
      33-64 bytes: 1111111 allocations
      65-128 bytes: 432154 allocations
      129-256 bytes: 432154 allocations
      257-512 bytes: 143210 allocations
      513-1024 bytes: 143209 allocations
      1025+ bytes: 293729 allocations
```

Expected regroup to spec buckets:
- le_16: 4567890
- 17_64: 1111110 + 1111111 = 2222221
- 65_256: 432154 + 432154 = 864308
- 257_1024: 143210 + 143209 = 286419
- gt_1024: 293729

- [ ] **Step 2: Create biojava-style fixture (no histogram, atomic tracker format)**

`perf_harness/tests/fixtures/alloc_fidelity/alloc_stats_biojava.txt` — real format from `c-biojava/alloc_track.c` (same shape as c-graphchi/alloc_track.c line 57):

```
Processing 1000 sequences from PF00104_default.fasta
...
Output written to scratch/biojava_default.csv
alloc_track: 182345 allocs, 340123456 bytes total, 182340 frees, 178945612 peak bytes
```

Expected:
- total_alloc_count: 182345
- total_alloc_bytes: 340123456
- size_histogram: None (not present in this format)
- peak_bytes (internal tracker peak live): 178945612

Note that `peak_bytes` from `alloc_track` is **peak live allocation**, not OS-reported RSS. The capture CLI (Task 8) collects OS RSS via `rss_poller`. The parser records the tracker's `peak_bytes` separately as a plausibility cross-check only.

- [ ] **Step 3: Write the failing test**

Append to `perf_harness/tests/test_alloc_parsers.py`:

```python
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
    assert result.tracker_peak_bytes == 178945612
```

- [ ] **Step 4: Run test, verify it fails**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v -k parse_c_alloc
```

Expected: `ImportError`.

- [ ] **Step 5: Implement the parser**

Append to `perf_harness/alloc_parsers.py`:

```python
# Xalan/luindex/lusearch style: "Allocation Statistics:" block with 8-bucket histogram
XALAN_MALLOC_CALLS_RE = re.compile(r"malloc calls:\s*(\d+)")
XALAN_TOTAL_BYTES_RE = re.compile(r"total bytes:\s*(\d+)")
XALAN_BUCKET_RE = re.compile(
    r"(\d+)-(\d+)?\+?\s*bytes:\s*(\d+)\s*allocations"
)
# Biojava/graphchi/sunflow/zxing style: "alloc_track: N allocs, M bytes total, F frees, P peak bytes"
ATOMIC_TRACKER_RE = re.compile(
    r"alloc_track:\s*(\d+)\s*allocs,\s*(\d+)\s*bytes\s*total,\s*(\d+)\s*frees,\s*(\d+)\s*peak\s*bytes"
)


@dataclass
class CAllocStatsResult:
    total_alloc_count: int
    total_alloc_bytes: int
    size_histogram: Optional[SizeHistogram]
    tracker_peak_bytes: Optional[int]


def parse_c_alloc_stats(text: str) -> CAllocStatsResult:
    """Parse --alloc-stats output.

    Supports two formats:
    - 'Allocation Statistics:' block (xalan/luindex/lusearch) with 8-bucket histogram
    - 'alloc_track: ...' one-liner (biojava/graphchi/sunflow/zxing) without histogram
    """
    atomic = ATOMIC_TRACKER_RE.search(text)
    if atomic and "Allocation Statistics:" not in text:
        return CAllocStatsResult(
            total_alloc_count=int(atomic.group(1)),
            total_alloc_bytes=int(atomic.group(2)),
            size_histogram=None,
            tracker_peak_bytes=int(atomic.group(4)),
        )

    mc = XALAN_MALLOC_CALLS_RE.search(text)
    tb = XALAN_TOTAL_BYTES_RE.search(text)
    if not mc or not tb:
        raise ValueError("No recognizable alloc-stats block found in input")

    # Parse 8-bucket histogram, regroup to 5 spec buckets
    le_16 = r17_32 = r33_64 = r65_128 = r129_256 = r257_512 = r513_1024 = r1025 = 0
    for m in XALAN_BUCKET_RE.finditer(text):
        lo = int(m.group(1))
        hi = m.group(2)
        count = int(m.group(3))
        # Buckets: 0-16, 17-32, 33-64, 65-128, 129-256, 257-512, 513-1024, 1025+
        if lo == 0 and hi == "16":
            le_16 = count
        elif lo == 17 and hi == "32":
            r17_32 = count
        elif lo == 33 and hi == "64":
            r33_64 = count
        elif lo == 65 and hi == "128":
            r65_128 = count
        elif lo == 129 and hi == "256":
            r129_256 = count
        elif lo == 257 and hi == "512":
            r257_512 = count
        elif lo == 513 and hi == "1024":
            r513_1024 = count
        elif lo == 1025 and hi is None:
            r1025 = count

    histogram = SizeHistogram(
        le_16=le_16,
        r17_64=r17_32 + r33_64,
        r65_256=r65_128 + r129_256,
        r257_1024=r257_512 + r513_1024,
        gt_1024=r1025,
    )

    return CAllocStatsResult(
        total_alloc_count=int(mc.group(1)),
        total_alloc_bytes=int(tb.group(1)),
        size_histogram=histogram,
        tracker_peak_bytes=None,
    )
```

Note: `XALAN_BUCKET_RE` won't correctly capture the `1025+` label (no high bound). Amend the regex:

```python
XALAN_BUCKET_RE = re.compile(
    r"\s*(\d+)(?:-(\d+))?(\+?)\s*bytes:\s*(\d+)\s*allocations"
)
```

And update the match-handling in the loop to read `m.group(1)`, `m.group(2)` (may be None), `m.group(3)` (`+` or empty), `m.group(4)` as count.

- [ ] **Step 6: Run test, verify it passes**

```bash
python3 -m pytest perf_harness/tests/test_alloc_parsers.py -v
```

Expected: all 10 tests pass.

- [ ] **Step 7: Commit**

```bash
git add perf_harness/alloc_parsers.py perf_harness/tests/test_alloc_parsers.py perf_harness/tests/fixtures/alloc_fidelity/
git commit -m "feat(alloc-fidelity): parse C --alloc-stats output in both shapes"
```

---

## Task 6: Ratio computation and threshold classification

**Files:**
- Create: `perf_harness/alloc_fidelity.py`
- Create: `perf_harness/tests/test_alloc_fidelity.py`

- [ ] **Step 1: Write the failing test**

Create `perf_harness/tests/test_alloc_fidelity.py`:

```python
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
```

- [ ] **Step 2: Run test, verify it fails**

```bash
python3 -m pytest perf_harness/tests/test_alloc_fidelity.py -v
```

Expected: `ModuleNotFoundError: perf_harness.alloc_fidelity`.

- [ ] **Step 3: Implement ratio computation**

Create `perf_harness/alloc_fidelity.py`:

```python
"""Ratios, thresholds, sanity gates, and markdown rendering for allocation fidelity.

See docs/superpowers/specs/2026-04-22-allocation-fidelity-validation-design.md
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from typing import Optional

from perf_harness.alloc_parsers import JavaAllocProfile, CAllocProfile


# Thresholds per spec Q7: |log2(ratio)| bands
MATCHED_LOG2 = 1.0           # 0.5x .. 2x
NOTED_LOG2 = math.log2(5.0)  # 2x .. 5x (and 0.2x .. 0.5x)


def classify_ratio(ratio: float) -> str:
    """matched | noted | flagged, per spec Q7."""
    if ratio <= 0:
        return "flagged"
    abs_log2 = abs(math.log2(ratio))
    if abs_log2 <= MATCHED_LOG2:
        return "matched"
    if abs_log2 <= NOTED_LOG2:
        return "noted"
    return "flagged"


_VERDICT_RANK = {"matched": 0, "noted": 1, "flagged": 2}
_RANK_VERDICT = {v: k for k, v in _VERDICT_RANK.items()}


@dataclass
class AllocRatioRow:
    benchmark: str
    mode: str  # "exact" or "aggregate"
    count_ratio: Optional[float]
    byte_ratio: float
    rss_ratio: float
    count_verdict: Optional[str]
    byte_verdict: str
    rss_verdict: str
    overall_verdict: str     # worst of the above
    verdict_suffix: str      # e.g. "RSS flag" if RSS is the worst dimension
    java: JavaAllocProfile
    c: CAllocProfile


def compute_row(java: JavaAllocProfile, c: CAllocProfile) -> AllocRatioRow:
    byte_ratio = java.total_alloc_bytes / c.total_alloc_bytes
    rss_ratio = java.peak_heap_bytes / c.peak_rss_bytes
    byte_verdict = classify_ratio(byte_ratio)
    rss_verdict = classify_ratio(rss_ratio)

    count_ratio: Optional[float] = None
    count_verdict: Optional[str] = None
    if java.total_alloc_count is not None:
        count_ratio = java.total_alloc_count / c.total_alloc_count
        count_verdict = classify_ratio(count_ratio)

    verdicts = [v for v in (count_verdict, byte_verdict, rss_verdict) if v is not None]
    worst_rank = max(_VERDICT_RANK[v] for v in verdicts)
    overall = _RANK_VERDICT[worst_rank]

    # Identify suffix: which dimension reached the worst rank
    suffix_bits = []
    if count_verdict is not None and _VERDICT_RANK[count_verdict] == worst_rank:
        suffix_bits.append("count")
    if _VERDICT_RANK[byte_verdict] == worst_rank:
        suffix_bits.append("bytes")
    if _VERDICT_RANK[rss_verdict] == worst_rank:
        suffix_bits.append("RSS")
    if overall == "matched":
        verdict_suffix = ""
    else:
        label = "flag" if overall == "flagged" else "note"
        verdict_suffix = ", ".join(f"{b} {label}" for b in suffix_bits)

    return AllocRatioRow(
        benchmark=java.benchmark,
        mode=java.mode,
        count_ratio=count_ratio,
        byte_ratio=byte_ratio,
        rss_ratio=rss_ratio,
        count_verdict=count_verdict,
        byte_verdict=byte_verdict,
        rss_verdict=rss_verdict,
        overall_verdict=overall,
        verdict_suffix=verdict_suffix,
        java=java,
        c=c,
    )
```

- [ ] **Step 4: Run test, verify it passes**

```bash
python3 -m pytest perf_harness/tests/test_alloc_fidelity.py -v
```

Expected: 5 passed.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/alloc_fidelity.py perf_harness/tests/test_alloc_fidelity.py
git commit -m "feat(alloc-fidelity): compute Java/C ratios with threshold classification"
```

---

## Task 7: Sanity gates

**Files:**
- Modify: `perf_harness/alloc_fidelity.py` (add sanity-gate functions)
- Modify: `perf_harness/tests/test_alloc_fidelity.py`

- [ ] **Step 1: Write the failing test**

Append to `perf_harness/tests/test_alloc_fidelity.py`:

```python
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
```

- [ ] **Step 2: Run test, verify it fails**

```bash
python3 -m pytest perf_harness/tests/test_alloc_fidelity.py -v -k "cross_check or determinism"
```

Expected: `ImportError`.

- [ ] **Step 3: Implement sanity gates**

Append to `perf_harness/alloc_fidelity.py`:

```python
@dataclass
class SanityGateFailure:
    reason: str
    details: dict


def jfr_gc_cross_check(jfr_bytes: int, gc_bytes: int) -> Optional[SanityGateFailure]:
    """JFR total bytes and -Xlog:gc total bytes must agree within +/- 5%."""
    if gc_bytes == 0:
        return SanityGateFailure(
            reason="JFR/GC cross-check: gc_bytes is zero",
            details={"jfr_bytes": jfr_bytes, "gc_bytes": gc_bytes},
        )
    ratio = jfr_bytes / gc_bytes
    if abs(ratio - 1.0) > 0.05:
        return SanityGateFailure(
            reason=f"JFR/GC bytes agreement out of tolerance: ratio={ratio:.3f}",
            details={"jfr_bytes": jfr_bytes, "gc_bytes": gc_bytes, "ratio": ratio},
        )
    return None


def determinism_check(run_a_bytes: int, run_b_bytes: int) -> Optional[SanityGateFailure]:
    """Two runs of the same benchmark must agree on total bytes within 1%."""
    if run_a_bytes == 0 or run_b_bytes == 0:
        return SanityGateFailure(
            reason="Determinism check: one run reported zero bytes",
            details={"run_a": run_a_bytes, "run_b": run_b_bytes},
        )
    ratio = run_a_bytes / run_b_bytes
    if abs(ratio - 1.0) > 0.01:
        return SanityGateFailure(
            reason=f"Determinism check failed: runs disagree by more than 1% (ratio={ratio:.4f})",
            details={"run_a": run_a_bytes, "run_b": run_b_bytes, "ratio": ratio},
        )
    return None
```

- [ ] **Step 4: Run test, verify it passes**

```bash
python3 -m pytest perf_harness/tests/test_alloc_fidelity.py -v
```

Expected: 9 passed.

- [ ] **Step 5: Commit**

```bash
git add perf_harness/alloc_fidelity.py perf_harness/tests/test_alloc_fidelity.py
git commit -m "feat(alloc-fidelity): sanity gates for JFR/GC agreement and determinism"
```

---

## Task 8: Capture CLI — `alloc_profile.py`

This task has no unit test — it drives real JVMs and C binaries. Validation is the smoke test in Task 11.

**Files:**
- Create: `perf_harness/alloc_profile.py`

- [ ] **Step 1: Write the CLI**

Create `perf_harness/alloc_profile.py`:

```python
#!/usr/bin/env python3
"""Capture Java and C allocation profiles for one benchmark.

Produces two JSON files under perf_harness/results_alloc_fidelity/:
- <bench>_<size>_java.json
- <bench>_<size>_c.json

Example:
    python3 -m perf_harness.alloc_profile \\
        --bench xalan --size default --mode exact --side both

Side selection:
    --side java  : only capture Java (JFR or GC log)
    --side c     : only capture C (--alloc-stats + RSS poller)
    --side both  : default

Mode selection (Java only):
    --mode exact     : JFR with -XX:-UseTLAB (deep-dive)
    --mode aggregate : -Xlog:gc* only (sanity-check)
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import subprocess
import sys
import time
from dataclasses import asdict
from pathlib import Path

from perf_harness.alloc_parsers import (
    JavaAllocProfile, CAllocProfile, SizeHistogram,
    parse_jfr_json, parse_gc_log, parse_c_alloc_stats,
)
from perf_harness.registry import load_registry
from perf_harness.rss_poller import RssPoller


RESULTS_DIR = Path("perf_harness/results_alloc_fidelity")
JFC_FILE = Path("perf_harness/alloc-capture.jfc").resolve()
DACAPO_JAR = Path("dacapo-23.11-MR2-chopin.jar").resolve()


def capture_java_exact(bench: str, size: str, out_dir: Path) -> JavaAllocProfile:
    """Run Java with JFR + -XX:-UseTLAB. Parse to JavaAllocProfile."""
    jfr_path = out_dir / f"{bench}_{size}.jfr"
    gc_log_path = out_dir / f"{bench}_{size}_java.gc.log"

    jdk_version = subprocess.check_output(
        ["java", "-version"], stderr=subprocess.STDOUT, text=True
    ).splitlines()[0]

    cmd = [
        "taskset", "-c", "0",
        "java",
        "-XX:-UseTLAB",
        "-XX:+UnlockDiagnosticVMOptions",
        f"-XX:StartFlightRecording=settings={JFC_FILE},filename={jfr_path}",
        "-XX:FlightRecorderOptions=stackdepth=64",
        f"-Xlog:gc*:file={gc_log_path}:time,level,tags",
        "-jar", str(DACAPO_JAR), "-s", size, "-n", "1", "--no-validation", bench,
    ]
    t0 = time.monotonic()
    subprocess.run(cmd, check=True)
    capture_wall = time.monotonic() - t0

    # Parse JFR
    jfr_json_text = subprocess.check_output(
        ["jfr", "print", "--json",
         "--events", "jdk.ObjectAllocationOutsideTLAB,jdk.ObjectAllocationInNewTLAB",
         str(jfr_path)],
        text=True,
    )
    jfr_result = parse_jfr_json(jfr_json_text)

    # Drop-event check
    summary_text = subprocess.check_output(
        ["jfr", "summary", str(jfr_path)], text=True
    )
    drop_events = 0
    for line in summary_text.splitlines():
        if "dropped" in line.lower() or "lost" in line.lower():
            parts = [p for p in line.split() if p.isdigit()]
            if parts:
                drop_events += int(parts[0])

    # Parse GC log for cross-check
    gc_text = gc_log_path.read_text()
    gc_result = parse_gc_log(gc_text)

    jfr_gc_agreement = (
        jfr_result.total_bytes / gc_result.total_alloc_bytes
        if gc_result.total_alloc_bytes > 0 else None
    )

    return JavaAllocProfile(
        benchmark=bench, size=size, mode="exact",
        host=platform.node(), jdk_version=jdk_version,
        capture_wall_seconds=capture_wall,
        total_alloc_count=jfr_result.total_count,
        total_alloc_bytes=jfr_result.total_bytes,
        peak_heap_bytes=gc_result.peak_heap_bytes,
        gc_count=gc_result.gc_count,
        size_histogram=jfr_result.histogram,
        top_types_by_bytes=jfr_result.top_types_by_bytes(n=5),
        jfr_gc_bytes_agreement=jfr_gc_agreement,
        jfr_drop_events=drop_events,
    )


def capture_java_aggregate(bench: str, size: str, out_dir: Path) -> JavaAllocProfile:
    """Run Java with -Xlog:gc*. Parse to JavaAllocProfile (aggregate mode)."""
    gc_log_path = out_dir / f"{bench}_{size}_java.gc.log"

    jdk_version = subprocess.check_output(
        ["java", "-version"], stderr=subprocess.STDOUT, text=True
    ).splitlines()[0]

    cmd = [
        "taskset", "-c", "0",
        "java",
        f"-Xlog:gc*,gc+heap=info:file={gc_log_path}:time,level,tags",
        "-jar", str(DACAPO_JAR), "-s", size, "-n", "1", "--no-validation", bench,
    ]
    t0 = time.monotonic()
    subprocess.run(cmd, check=True)
    capture_wall = time.monotonic() - t0

    gc_text = gc_log_path.read_text()
    gc_result = parse_gc_log(gc_text)

    return JavaAllocProfile(
        benchmark=bench, size=size, mode="aggregate",
        host=platform.node(), jdk_version=jdk_version,
        capture_wall_seconds=capture_wall,
        total_alloc_count=None,
        total_alloc_bytes=gc_result.total_alloc_bytes,
        peak_heap_bytes=gc_result.peak_heap_bytes,
        gc_count=gc_result.gc_count,
        size_histogram=None, top_types_by_bytes=None,
        jfr_gc_bytes_agreement=None, jfr_drop_events=None,
    )


def capture_c(bench: str, size: str, out_dir: Path) -> CAllocProfile:
    """Run the C benchmark with --alloc-stats, poll RSS, parse output."""
    registry = load_registry()
    c_entry = registry[bench].c
    binary = Path(c_entry.cwd) / c_entry.binary.lstrip("./")
    cwd = Path(c_entry.cwd).resolve()

    stdout_path = out_dir / f"{bench}_{size}_c.stdout.txt"
    stderr_path = out_dir / f"{bench}_{size}_c.stderr.txt"

    with open(stdout_path, "w") as out_f, open(stderr_path, "w") as err_f:
        proc = subprocess.Popen(
            ["taskset", "-c", "0", str(binary), "-s", size, "--alloc-stats"],
            cwd=cwd, stdout=out_f, stderr=err_f,
        )
        poller = RssPoller(proc.pid, interval_ms=100, track_descendants=True)
        poller.start()
        proc.wait()
        poller.stop()

    stdout = stdout_path.read_text()
    stderr = stderr_path.read_text()
    parse_result = parse_c_alloc_stats(stdout + "\n" + stderr)

    return CAllocProfile(
        benchmark=bench, size=size,
        total_alloc_count=parse_result.total_alloc_count,
        total_alloc_bytes=parse_result.total_alloc_bytes,
        size_histogram=parse_result.size_histogram or SizeHistogram(0, 0, 0, 0, 0),
        peak_rss_bytes=poller.peak_rss_kb() * 1024,
    )


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--bench", required=True)
    ap.add_argument("--size", default="default")
    ap.add_argument("--mode", choices=["exact", "aggregate"], default="aggregate")
    ap.add_argument("--side", choices=["java", "c", "both"], default="both")
    args = ap.parse_args()

    out_dir = RESULTS_DIR
    out_dir.mkdir(parents=True, exist_ok=True)

    if args.side in ("java", "both"):
        if args.mode == "exact":
            java = capture_java_exact(args.bench, args.size, out_dir)
        else:
            java = capture_java_aggregate(args.bench, args.size, out_dir)
        (out_dir / f"{args.bench}_{args.size}_java.json").write_text(
            json.dumps(java.to_json(), indent=2)
        )
        print(f"Wrote {args.bench}_{args.size}_java.json")

    if args.side in ("c", "both"):
        c = capture_c(args.bench, args.size, out_dir)
        (out_dir / f"{args.bench}_{args.size}_c.json").write_text(
            json.dumps(c.to_json(), indent=2)
        )
        print(f"Wrote {args.bench}_{args.size}_c.json")

    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Add `.gitignore` entries for raw artifacts**

Append to `benchmarks/.gitignore`:

```
perf_harness/results_alloc_fidelity/*.jfr
perf_harness/results_alloc_fidelity/*.gc.log
perf_harness/results_alloc_fidelity/*.stdout.txt
perf_harness/results_alloc_fidelity/*.stderr.txt
```

(JSON summaries are NOT ignored — they are committed.)

- [ ] **Step 3: Smoke-test the CLI locally (help text only)**

```bash
python3 -m perf_harness.alloc_profile --help
```

Expected: argparse help displayed, no import errors.

- [ ] **Step 4: Commit**

```bash
git add perf_harness/alloc_profile.py benchmarks/.gitignore
git commit -m "feat(alloc-fidelity): CLI to capture Java (JFR) and C (--alloc-stats) profiles"
```

---

## Task 9: Report generator — `alloc_fidelity_report.py`

**Files:**
- Modify: `perf_harness/alloc_fidelity.py` (add rendering functions)
- Modify: `perf_harness/tests/test_alloc_fidelity.py`
- Create: `perf_harness/alloc_fidelity_report.py`

- [ ] **Step 1: Write the failing test for the renderer**

Append to `perf_harness/tests/test_alloc_fidelity.py`:

```python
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
```

- [ ] **Step 2: Run test, verify it fails**

```bash
python3 -m pytest perf_harness/tests/test_alloc_fidelity.py -v -k render
```

Expected: `ImportError`.

- [ ] **Step 3: Implement renderers**

Append to `perf_harness/alloc_fidelity.py`:

```python
def _fmt_bytes(n: int) -> str:
    for unit, cutoff in [("GB", 1024**3), ("MB", 1024**2), ("KB", 1024)]:
        if n >= cutoff:
            return f"{n/cutoff:.2f} {unit}"
    return f"{n} B"


def _fmt_count(n: int) -> str:
    if n >= 1_000_000:
        return f"{n/1_000_000:.1f}M"
    if n >= 1_000:
        return f"{n/1_000:.1f}K"
    return str(n)


def _fmt_ratio(r: Optional[float]) -> str:
    return "—" if r is None else f"{r:.2f}×"


def render_scorecard_table(rows: list[AllocRatioRow]) -> str:
    """Emit the 7-row scorecard table for docs/benchmark-fidelity-scorecard.md."""
    out = [
        "| Benchmark | Mode | C allocs | Java allocs | Count ratio | C bytes | Java bytes | Byte ratio | RSS ratio | Verdict |",
        "|-----------|:----:|---------:|------------:|:-----------:|--------:|-----------:|:---------:|:---------:|:-------:|",
    ]
    for r in rows:
        c_allocs = _fmt_count(r.c.total_alloc_count) if r.mode == "exact" else "—"
        j_allocs = (
            _fmt_count(r.java.total_alloc_count)
            if r.java.total_alloc_count is not None else "—"
        )
        verdict = r.overall_verdict
        if r.verdict_suffix:
            verdict = f"{verdict} ({r.verdict_suffix})"
        out.append(
            f"| c-{r.benchmark} | {r.mode} | {c_allocs} | {j_allocs} | "
            f"{_fmt_ratio(r.count_ratio)} | "
            f"{_fmt_bytes(r.c.total_alloc_bytes)} | "
            f"{_fmt_bytes(r.java.total_alloc_bytes)} | "
            f"{_fmt_ratio(r.byte_ratio)} | {_fmt_ratio(r.rss_ratio)} | {verdict} |"
        )
    return "\n".join(out) + "\n"


def render_fidelity_block(row: AllocRatioRow) -> str:
    """Emit the 'Allocation Pressure' section for c-<bench>/FIDELITY.md."""
    if row.mode == "aggregate":
        return (
            f"## Allocation Pressure (vs Java DaCapo, {row.java.size} size)\n\n"
            f"Captured via `-Xlog:gc*` aggregate on {row.java.host}, "
            f"{row.java.jdk_version.strip()}.\n\n"
            f"| Metric | C | Java | Ratio |\n"
            f"|---|---:|---:|:---:|\n"
            f"| Allocated bytes | {_fmt_bytes(row.c.total_alloc_bytes)} | "
            f"{_fmt_bytes(row.java.total_alloc_bytes)} | {_fmt_ratio(row.byte_ratio)} |\n"
            f"| Peak RSS / heap | {_fmt_bytes(row.c.peak_rss_bytes)} | "
            f"{_fmt_bytes(row.java.peak_heap_bytes)} | {_fmt_ratio(row.rss_ratio)} |\n\n"
            f"**Verdict: {row.overall_verdict}**"
            f"{' (' + row.verdict_suffix + ')' if row.verdict_suffix else ''}\n"
        )

    hist_rows = []
    c_total = max(1, row.c.total_alloc_count)
    j_total = max(1, row.java.total_alloc_count or 1)
    for label, c_val, j_val in [
        ("≤ 16 B", row.c.size_histogram.le_16, row.java.size_histogram.le_16),
        ("17–64 B", row.c.size_histogram.r17_64, row.java.size_histogram.r17_64),
        ("65–256 B", row.c.size_histogram.r65_256, row.java.size_histogram.r65_256),
        ("257–1024 B", row.c.size_histogram.r257_1024, row.java.size_histogram.r257_1024),
        ("> 1024 B", row.c.size_histogram.gt_1024, row.java.size_histogram.gt_1024),
    ]:
        hist_rows.append(
            f"| {label} | {100*c_val/c_total:.1f}% | {100*j_val/j_total:.1f}% |"
        )

    top_types_lines = []
    j_alloc_bytes = max(1, row.java.total_alloc_bytes)
    for t in row.java.top_types_by_bytes or []:
        pct = 100 * t["bytes"] / j_alloc_bytes
        top_types_lines.append(
            f"- `{t['class']}` — {_fmt_bytes(t['bytes'])}, "
            f"{_fmt_count(t['count'])} objects, {pct:.1f}% of total"
        )

    return (
        f"## Allocation Pressure (vs Java DaCapo, {row.java.size} size)\n\n"
        f"Captured via JFR with `-XX:-UseTLAB` on {row.java.host}, "
        f"{row.java.jdk_version.strip()}.\n"
        f"Raw data: `perf_harness/results_alloc_fidelity/{row.benchmark}_{row.java.size}.jfr` (gitignored).\n\n"
        f"| Metric | C | Java | Ratio |\n"
        f"|---|---:|---:|:---:|\n"
        f"| Allocation count | {_fmt_count(row.c.total_alloc_count)} | "
        f"{_fmt_count(row.java.total_alloc_count)} | {_fmt_ratio(row.count_ratio)} |\n"
        f"| Allocated bytes | {_fmt_bytes(row.c.total_alloc_bytes)} | "
        f"{_fmt_bytes(row.java.total_alloc_bytes)} | {_fmt_ratio(row.byte_ratio)} |\n"
        f"| Peak RSS / heap | {_fmt_bytes(row.c.peak_rss_bytes)} | "
        f"{_fmt_bytes(row.java.peak_heap_bytes)} | {_fmt_ratio(row.rss_ratio)} |\n\n"
        f"### Size distribution (% of total allocations)\n\n"
        f"| Bucket | C | Java |\n|---|---:|---:|\n"
        + "\n".join(hist_rows) + "\n\n"
        f"### Top 5 Java allocation types (by bytes)\n\n"
        + ("\n".join(top_types_lines) if top_types_lines else "_(none recorded)_") + "\n\n"
        f"**Verdict: {row.overall_verdict}**"
        f"{' (' + row.verdict_suffix + ')' if row.verdict_suffix else ''}\n"
    )
```

- [ ] **Step 4: Create the report CLI**

Create `perf_harness/alloc_fidelity_report.py`:

```python
#!/usr/bin/env python3
"""Read JSON captures and emit the allocation fidelity scorecard + per-bench blocks.

Example:
    python3 -m perf_harness.alloc_fidelity_report \\
        --results-dir perf_harness/results_alloc_fidelity \\
        --scorecard-out scratch/alloc_scorecard.md
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from perf_harness.alloc_parsers import (
    JavaAllocProfile, CAllocProfile, SizeHistogram,
)
from perf_harness.alloc_fidelity import (
    compute_row, render_scorecard_table, render_fidelity_block,
)


def _load_java(path: Path) -> JavaAllocProfile:
    d = json.loads(path.read_text())
    sh = d.get("size_histogram")
    return JavaAllocProfile(
        benchmark=d["benchmark"], size=d["size"], mode=d["mode"],
        host=d["host"], jdk_version=d["jdk_version"],
        capture_wall_seconds=d["capture_wall_seconds"],
        total_alloc_count=d["total_alloc_count"],
        total_alloc_bytes=d["total_alloc_bytes"],
        peak_heap_bytes=d["peak_heap_bytes"],
        gc_count=d["gc_count"],
        size_histogram=SizeHistogram(
            le_16=sh["le_16"], r17_64=sh["17_64"], r65_256=sh["65_256"],
            r257_1024=sh["257_1024"], gt_1024=sh["gt_1024"],
        ) if sh else None,
        top_types_by_bytes=d["top_types_by_bytes"],
        jfr_gc_bytes_agreement=d["jfr_gc_bytes_agreement"],
        jfr_drop_events=d["jfr_drop_events"],
    )


def _load_c(path: Path) -> CAllocProfile:
    d = json.loads(path.read_text())
    sh = d["size_histogram"]
    return CAllocProfile(
        benchmark=d["benchmark"], size=d["size"],
        total_alloc_count=d["total_alloc_count"],
        total_alloc_bytes=d["total_alloc_bytes"],
        size_histogram=SizeHistogram(
            le_16=sh["le_16"], r17_64=sh["17_64"], r65_256=sh["65_256"],
            r257_1024=sh["257_1024"], gt_1024=sh["gt_1024"],
        ),
        peak_rss_bytes=d["peak_rss_bytes"],
    )


# Canonical order for the scorecard table
BENCHMARK_ORDER = ["xalan", "lusearch", "luindex", "sunflow", "graphchi", "biojava", "zxing"]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--results-dir", default="perf_harness/results_alloc_fidelity")
    ap.add_argument("--scorecard-out", default="scratch/alloc_scorecard.md")
    ap.add_argument("--size", default="default")
    args = ap.parse_args()

    results = Path(args.results_dir)
    rows = []
    for bench in BENCHMARK_ORDER:
        jp = results / f"{bench}_{args.size}_java.json"
        cp = results / f"{bench}_{args.size}_c.json"
        if not jp.exists() or not cp.exists():
            print(f"skipping {bench}: missing {jp.name} or {cp.name}", file=sys.stderr)
            continue
        java = _load_java(jp)
        c = _load_c(cp)
        rows.append(compute_row(java, c))

    scorecard = render_scorecard_table(rows)
    Path(args.scorecard_out).parent.mkdir(parents=True, exist_ok=True)
    Path(args.scorecard_out).write_text(scorecard)
    print(f"Scorecard → {args.scorecard_out}")

    for r in rows:
        block_path = results / f"{r.benchmark}_{args.size}_fidelity_block.md"
        block_path.write_text(render_fidelity_block(r))
        print(f"Fidelity block → {block_path}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 5: Run tests, verify they pass**

```bash
python3 -m pytest perf_harness/tests/test_alloc_fidelity.py -v
```

Expected: 12 passed.

- [ ] **Step 6: Commit**

```bash
git add perf_harness/alloc_fidelity.py perf_harness/alloc_fidelity_report.py perf_harness/tests/test_alloc_fidelity.py
git commit -m "feat(alloc-fidelity): render scorecard table and per-bench FIDELITY blocks"
```

---

## Task 10: Sync tooling to Linux host

**Files:** none (environment setup)

- [ ] **Step 1: Push the branch to the Linux host via git**

From the macOS dev machine:

```bash
git push origin feat/c-fop
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && git fetch origin && git checkout feat/c-fop && git pull"
```

Expected: branch checked out on the Linux host, all files present.

- [ ] **Step 2: Verify JDK and jfr are available on the Linux host**

```bash
ssh ubuntu@3.92.188.172 "java -version && which jfr && jfr --version"
```

Expected: Java 21.x, `jfr` at `/usr/lib/jvm/.../bin/jfr`, version matching the JDK.

- [ ] **Step 3: Verify C binaries are built at default size on the Linux host**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  for d in c-xalan c-lusearch c-luindex c-sunflow c-graphchi c-biojava c-zxing; do \
    [ -x \$d/\${d#c-} ] && echo \"\$d: ok\" || echo \"\$d: MISSING\"; \
  done"
```

Expected: all seven say `ok`. If any is missing, run `cmake -S . -B build && cmake --build build -j` on the host first.

- [ ] **Step 4: Smoke-test the JFC config on the Linux host**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  java -XX:+UnlockDiagnosticVMOptions \
    -XX:StartFlightRecording=settings=perf_harness/alloc-capture.jfc,filename=/tmp/smoke.jfr,duration=2s \
    -version && jfr summary /tmp/smoke.jfr | grep -i Allocation"
```

Expected: `jdk.ObjectAllocationOutsideTLAB` listed in summary, non-zero count.

- [ ] **Step 5: Commit if any changes were needed (likely none — this is verification)**

No commit expected from this task unless the smoke test surfaces a JFC config bug, in which case fix and commit with `fix(alloc-fidelity): JFC config ...`.

---

## Task 11: Smoke test on c-biojava (execution)

This is a validation run, not a code change. The biojava Java output is byte-identical to C across all three sizes, so it's the highest-confidence "tooling produces sensible numbers" checkpoint. If biojava's ratio comes back as 50× or the JSON shape is wrong, the tooling is broken, not the port.

**Files:**
- Create: `perf_harness/results_alloc_fidelity/biojava_default_java.json`
- Create: `perf_harness/results_alloc_fidelity/biojava_default_c.json`

- [ ] **Step 1: Run the capture on the Linux host**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench biojava --size default --mode aggregate --side both"
```

Expected output on stderr:
```
Wrote biojava_default_java.json
Wrote biojava_default_c.json
```

- [ ] **Step 2: Inspect the JSON output for sanity**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  cat perf_harness/results_alloc_fidelity/biojava_default_java.json && \
  echo --- && \
  cat perf_harness/results_alloc_fidelity/biojava_default_c.json"
```

Expected Java JSON:
- `mode` = `"aggregate"`
- `total_alloc_bytes` between 100 MB and 2 GB (plausible for biojava default — 22 MB FASTA input, BioJava loads whole file)
- `peak_heap_bytes` > 0, < 2 GB
- `gc_count` > 0

Expected C JSON:
- `total_alloc_bytes` between 100 MB and 2 GB (C biojava loads the same input; should be ~340 MB per existing alloc profile estimate)
- `peak_rss_bytes` > 0
- `total_alloc_count` > 0

If either JSON has zero bytes or impossible peaks, tooling is broken — debug before proceeding.

- [ ] **Step 3: Run the report to compute the ratio**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_fidelity_report --size default && \
  cat scratch/alloc_scorecard.md"
```

Expected: one row for c-biojava with verdict `matched` (byte ratio expected between 0.5× and 2× based on the existing 340 MB C estimate and biojava being well-validated).

If verdict is `noted` or `flagged`: investigate before moving on — may indicate a parser bug or an unexpected allocation-path difference.

- [ ] **Step 4: Commit the JSON summaries**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  git add perf_harness/results_alloc_fidelity/biojava_default_*.json && \
  git commit -m 'data(alloc-fidelity): biojava default captures (smoke test)'"
```

(Raw .gc.log files are gitignored per Task 8; only JSON is committed.)

---

## Task 12: Sanity-check captures (sunflow, graphchi, zxing)

With biojava green, run aggregate captures on the other three sanity-check benchmarks.

**Files:**
- Create: `perf_harness/results_alloc_fidelity/<bench>_default_java.json` × 3
- Create: `perf_harness/results_alloc_fidelity/<bench>_default_c.json` × 3

- [ ] **Step 1: Capture sunflow**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench sunflow --size default --mode aggregate --side both"
```

Expected: two JSON files. Byte ratio from existing scorecard suggests sunflow at ~1.5× (C 3.1 MB vs Java ~5 MB at aggregate granularity — note C number is alloc_track total, not RSS).

- [ ] **Step 2: Capture graphchi**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench graphchi --size default --mode aggregate --side both"
```

Expected: total_alloc_bytes on C side around 3.6 GB (per existing profile). Java total_alloc_bytes likely similar.

- [ ] **Step 3: Capture zxing (small size)**

Note: zxing is small-only per `benchmarks.yaml`. Override the default:

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench zxing --size small --mode aggregate --side both"
```

- [ ] **Step 4: Rerun the report**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_fidelity_report --size default && \
  cat scratch/alloc_scorecard.md"
```

Expected: 4 aggregate-mode rows (biojava, sunflow, graphchi). Zxing will be missing from a `--size default` report — that's correct; it only has a small-size capture. Run the report a second time with `--size small` to include zxing, or inspect the zxing files directly.

- [ ] **Step 5: Commit the JSON summaries**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  git add perf_harness/results_alloc_fidelity/{sunflow,graphchi,zxing}_*_*.json && \
  git commit -m 'data(alloc-fidelity): sanity-check captures for sunflow/graphchi/zxing'"
```

---

## Task 13: Deep-dive capture — luindex

luindex is the smallest of the three deep-dives; run it first so any JFR-specific tooling issues surface cheaply before committing to the 15-45 min xalan/lusearch runs.

**Files:**
- Create: `perf_harness/results_alloc_fidelity/luindex_default_java.json`
- Create: `perf_harness/results_alloc_fidelity/luindex_default_c.json`

- [ ] **Step 1: First-run capture**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench luindex --size default --mode exact --side both"
```

Expected: wall time 5-15 min (Java with `-XX:-UseTLAB` is slow). Two JSON files emitted.

- [ ] **Step 2: Inspect JFR sanity fields**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -c \"
import json
d = json.load(open('perf_harness/results_alloc_fidelity/luindex_default_java.json'))
print('total_count:', d['total_alloc_count'])
print('total_bytes:', d['total_alloc_bytes'])
print('jfr_gc_agreement:', d['jfr_gc_bytes_agreement'])
print('jfr_drop_events:', d['jfr_drop_events'])
print('top_types[0:3]:', d['top_types_by_bytes'][:3] if d['top_types_by_bytes'] else [])
\""
```

Expected:
- `total_alloc_count` > 1M (luindex indexes thousands of Wikipedia articles)
- `jfr_gc_bytes_agreement` in [0.95, 1.05] — sanity gate 1
- `jfr_drop_events` == 0 — sanity gate 2

If `jfr_gc_bytes_agreement` is out of range: the capture is suspect. Increase `maxsize`/`maxage` in `alloc-capture.jfc` and rerun.
If `jfr_drop_events` > 0: same remediation.

- [ ] **Step 3: Second-run determinism check**

Move the first-run JSON aside and rerun:

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  cp perf_harness/results_alloc_fidelity/luindex_default_java.json /tmp/luindex_run_a.json && \
  python3 -m perf_harness.alloc_profile \
    --bench luindex --size default --mode exact --side java && \
  python3 -c \"
import json
from perf_harness.alloc_fidelity import determinism_check
a = json.load(open('/tmp/luindex_run_a.json'))['total_alloc_bytes']
b = json.load(open('perf_harness/results_alloc_fidelity/luindex_default_java.json'))['total_alloc_bytes']
fail = determinism_check(a, b)
print('OK' if fail is None else f'FAIL: {fail.reason}')
\""
```

Expected: `OK`. If `FAIL`: investigate — either JFR non-determinism or benchmark non-determinism. Resolve before moving on.

- [ ] **Step 4: Commit**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  git add perf_harness/results_alloc_fidelity/luindex_default_*.json && \
  git commit -m 'data(alloc-fidelity): luindex default deep-dive capture'"
```

---

## Task 14: Deep-dive capture — lusearch

**Files:**
- Create: `perf_harness/results_alloc_fidelity/lusearch_default_java.json`
- Create: `perf_harness/results_alloc_fidelity/lusearch_default_c.json`

- [ ] **Step 1: Note prerequisite — lusearch needs the luindex index**

On the Linux host, confirm the C luindex index exists:

```bash
ssh ubuntu@3.92.188.172 "ls revisit_quantifying_gc/benchmarks/c-luindex/index/"
```

Expected: `index.bin`, `norms.bin` present. If missing, run:
```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks/c-luindex && ./luindex -s default"
```

- [ ] **Step 2: Capture**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench lusearch --size default --mode exact --side both"
```

Expected: 10-30 min wall time.

- [ ] **Step 3: Inspect sanity fields (same checks as luindex Task 13 Step 2)**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -c \"
import json
d = json.load(open('perf_harness/results_alloc_fidelity/lusearch_default_java.json'))
print('total_count:', d['total_alloc_count'])
print('jfr_gc_agreement:', d['jfr_gc_bytes_agreement'])
print('jfr_drop_events:', d['jfr_drop_events'])
\""
```

- [ ] **Step 4: Determinism rerun (same procedure as Task 13 Step 3, substituting lusearch)**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  cp perf_harness/results_alloc_fidelity/lusearch_default_java.json /tmp/lusearch_run_a.json && \
  python3 -m perf_harness.alloc_profile \
    --bench lusearch --size default --mode exact --side java && \
  python3 -c \"
import json
from perf_harness.alloc_fidelity import determinism_check
a = json.load(open('/tmp/lusearch_run_a.json'))['total_alloc_bytes']
b = json.load(open('perf_harness/results_alloc_fidelity/lusearch_default_java.json'))['total_alloc_bytes']
fail = determinism_check(a, b)
print('OK' if fail is None else f'FAIL: {fail.reason}')
\""
```

- [ ] **Step 5: Commit**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  git add perf_harness/results_alloc_fidelity/lusearch_default_*.json && \
  git commit -m 'data(alloc-fidelity): lusearch default deep-dive capture'"
```

---

## Task 15: Deep-dive capture — xalan

**Files:**
- Create: `perf_harness/results_alloc_fidelity/xalan_default_java.json`
- Create: `perf_harness/results_alloc_fidelity/xalan_default_c.json`

- [ ] **Step 1: Capture**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_profile \
    --bench xalan --size default --mode exact --side both"
```

Expected: 15-45 min wall time. xalan has the highest allocation rate; this is the slowest capture.

- [ ] **Step 2: Inspect sanity fields (same checks as Task 13 Step 2)**

Pay particular attention to `jfr_drop_events`. If non-zero:

```bash
# Edit alloc-capture.jfc — raise maxsize and maxage
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  sed -i 's/maxsize=[0-9]*[kKmMgG]/maxsize=2g/' perf_harness/alloc-capture.jfc && \
  sed -i 's/maxage=[0-9]*[smh]/maxage=120m/' perf_harness/alloc-capture.jfc"
```

Then rerun Step 1.

- [ ] **Step 3: Determinism rerun (same procedure as Task 13 Step 3, substituting xalan)**

- [ ] **Step 4: Compare against the suspected 60× RSS gap**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  python3 -m perf_harness.alloc_fidelity_report --size default && \
  grep -A1 'c-xalan' scratch/alloc_scorecard.md"
```

Expected: either
- RSS ratio comes back in the `noted` band (< 5×) → the 60× number was a poller artifact; note and move on.
- RSS ratio flagged (> 5×) → real working-set divergence; document in `c-xalan/FIDELITY.md` as a thesis caveat (per spec Risk 3).

Either outcome is valid for this task — the validation surfaces the answer.

- [ ] **Step 5: Commit**

```bash
ssh ubuntu@3.92.188.172 "cd revisit_quantifying_gc/benchmarks && \
  git add perf_harness/results_alloc_fidelity/xalan_default_*.json perf_harness/alloc-capture.jfc && \
  git commit -m 'data(alloc-fidelity): xalan default deep-dive capture'"
```

---

## Task 16: Write scorecard section and per-benchmark FIDELITY.md updates

**Files:**
- Modify: `docs/benchmark-fidelity-scorecard.md`
- Modify: `c-xalan/FIDELITY.md`, `c-luindex/VALIDATION.md`, `c-biojava/FIDELITY.md`, `c-zxing/FIDELITY.md`
- Create: `c-lusearch/FIDELITY.md`, `c-sunflow/FIDELITY.md`, `c-graphchi/FIDELITY.md`

- [ ] **Step 1: Regenerate scorecard and per-bench blocks**

Pull the committed JSON back to macOS:

```bash
git pull origin feat/c-fop
python3 -m perf_harness.alloc_fidelity_report --size default
```

This produces:
- `scratch/alloc_scorecard.md` — the 7-row table (6 rows at `--size default` + rerun with `--size small` appends zxing)
- `perf_harness/results_alloc_fidelity/<bench>_default_fidelity_block.md` — per-benchmark section

- [ ] **Step 2: Insert the scorecard section into `docs/benchmark-fidelity-scorecard.md`**

Add a new top-level section after "Validated Default-Size Results" and before "Key Fixes Applied":

```markdown
## Allocation Pressure Fidelity

Captured 2026-04-22 on c6g.metal (aarch64, Java 21). See the design and plan
under `docs/superpowers/{specs,plans}/2026-04-22-allocation-fidelity-validation*`
for method.

<paste contents of scratch/alloc_scorecard.md here>

Interpretation bands: 0.5-2x matched, 2-5x noted, >5x flagged; per Java/C dimension.
Verdict is the worst dimension's classification with a suffix identifying which.
```

- [ ] **Step 3: Append per-benchmark block to each FIDELITY.md**

For each of `c-xalan/FIDELITY.md`, `c-luindex/VALIDATION.md`, `c-biojava/FIDELITY.md`, `c-zxing/FIDELITY.md`: append the contents of the corresponding `<bench>_default_fidelity_block.md` (or `zxing_small_fidelity_block.md`).

For benchmarks whose FIDELITY.md does not yet exist (`c-lusearch`, `c-sunflow`, `c-graphchi`):

```bash
for b in lusearch sunflow graphchi; do
  cat > c-$b/FIDELITY.md <<EOF
# c-$b Fidelity Assessment

## Status: INCLUDED in study

See \`docs/benchmark-fidelity-scorecard.md\` for output equivalence, algorithm
equivalence, and inclusion details.

EOF
  cat perf_harness/results_alloc_fidelity/${b}_default_fidelity_block.md >> c-$b/FIDELITY.md
done
```

- [ ] **Step 4: Commit**

```bash
git add docs/benchmark-fidelity-scorecard.md c-*/FIDELITY.md c-luindex/VALIDATION.md
git commit -m "docs(alloc-fidelity): add allocation pressure fidelity to scorecard and per-bench"
```

- [ ] **Step 5: (Optional) Update `C_BENCHMARKS.md` allocation profiles table**

Existing `C_BENCHMARKS.md` has an "Allocation Profiles" table with C-side numbers. Add a column for Java total bytes and the ratio for each row where we now have a capture. Small doc-hygiene task — skip if scope tight.

---

## Self-Review

Against the spec:

- **Goal: per-benchmark allocation-pressure ratio row for each in-scope benchmark, output in scorecard and FIDELITY.md** — covered by Tasks 16 (scorecard + FIDELITY.md) + Tasks 11-15 (capture).
- **Non-goals (no CI gate, no lifetime distribution, no re-timing, no h2/pmd/avrora/fop)** — plan does not add any CI hook, does not instrument for lifetimes, does not touch timing. h2/pmd/avrora/fop are not in any capture task.
- **Deep-dives via JFR + -XX:-UseTLAB** — Tasks 3, 8, 13-15.
- **Sanity via -Xlog:gc*** — Tasks 4, 8, 11-12.
- **Custom JFC file committed** — Task 1.
- **JIT stays enabled, -Xint NOT used** — Task 8 command does not include `-Xint`.
- **Cross-check JFR vs -Xlog:gc within 5%** — Task 7 (`jfr_gc_cross_check`), Tasks 13-15 Step 2.
- **Zero JFR drop events gate** — Task 8 populates `jfr_drop_events`, Tasks 13-15 Step 2 inspect it.
- **Two-run determinism within 1%** — Task 7 (`determinism_check`), Tasks 13-15 Step 3.
- **Thresholds: 0.5-2x matched, 2-5x noted, >5x flagged** — Task 6 (`classify_ratio`).
- **Per-row verdict is worst dimension with suffix** — Task 6 (`compute_row`, `verdict_suffix`).
- **Raw artifacts gitignored, JSON committed** — Task 8 .gitignore update; Tasks 11-15 commit only .json.
- **Default size only** — every capture task passes `--size default` (zxing: `--size small` is the exception, per scorecard scoping).

Placeholder scan: no TBD/TODO/"handle edge cases"/"similar to Task N" — every step has concrete commands and (where applicable) complete code. The one boundary note: Task 5 Step 5 has an amendment instruction for the regex; the full final regex is given in the same step.

Type/method consistency: `compute_row`, `classify_ratio`, `render_scorecard_table`, `render_fidelity_block`, `jfr_gc_cross_check`, `determinism_check`, `parse_jfr_json`, `parse_gc_log`, `parse_c_alloc_stats`, `JavaAllocProfile`, `CAllocProfile`, `SizeHistogram`, `AllocRatioRow`, `SanityGateFailure` — names used consistently across Tasks 2-9 and across tests + implementation.

---

## Execution

Plan complete and saved to `docs/superpowers/plans/2026-04-22-allocation-fidelity-validation.md`.
