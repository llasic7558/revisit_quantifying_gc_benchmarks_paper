"""Parsers and data models for Java/C allocation profiles.

See docs/superpowers/specs/2026-04-22-allocation-fidelity-validation-design.md
"""
from __future__ import annotations

import json
import re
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


@dataclass
class JfrParseResult:
    total_count: int
    total_bytes: int
    histogram: SizeHistogram
    _bytes_by_class: dict = field(default_factory=dict)
    _count_by_class: dict = field(default_factory=dict)

    def top_types_by_bytes(self, n: int = 5) -> list:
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
    from `jfr print --json <file>` output.

    Loads the entire JSON document; usable on small fixture inputs only.
    Production captures with millions of events must use
    aggregate_jfr_event_lines() against the streaming text format instead.
    """
    data = json.loads(text)
    events = data.get("recording", {}).get("events", [])
    buckets: dict = {"le_16": 0, "r17_64": 0, "r65_256": 0, "r257_1024": 0, "gt_1024": 0}
    total_count = 0
    total_bytes = 0
    bytes_by_class: dict = {}
    count_by_class: dict = {}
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


# "  objectClass = java.lang.String (classLoader = bootstrap)"
_JFR_TEXT_CLASS_RE = re.compile(r"^\s*objectClass = ([^\s(]+)")
# "  allocationSize = 32 bytes"
_JFR_TEXT_SIZE_RE = re.compile(r"^\s*allocationSize = (\d+) bytes")


def aggregate_jfr_event_lines(lines) -> JfrParseResult:
    """Stream-aggregate ObjectAllocation events from `jfr print` text output.

    Each event spans multiple lines; we pair the objectClass and allocationSize
    fields within each event. Memory is O(unique-classes), not O(events) — usable
    on real captures with tens of millions of events. Caller must restrict the
    input to the two allocation event types via `--events jdk.ObjectAllocation*`
    on the jfr command line; this function does not filter by event type.
    """
    buckets: dict = {"le_16": 0, "r17_64": 0, "r65_256": 0, "r257_1024": 0, "gt_1024": 0}
    total_count = 0
    total_bytes = 0
    bytes_by_class: dict = {}
    count_by_class: dict = {}
    pending_class = None
    for line in lines:
        if (m := _JFR_TEXT_CLASS_RE.match(line)) is not None:
            pending_class = m.group(1)
        elif pending_class is not None and (m := _JFR_TEXT_SIZE_RE.match(line)) is not None:
            size = int(m.group(1))
            total_count += 1
            total_bytes += size
            buckets[_bucket_for(size)] += 1
            bytes_by_class[pending_class] = bytes_by_class.get(pending_class, 0) + size
            count_by_class[pending_class] = count_by_class.get(pending_class, 0) + 1
            pending_class = None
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


# "[0.050s][info][gc] GC(0) Pause Young (Normal) (G1 Evacuation Pause) 100M->20M(200M) 22.500ms"
# Also matches timestamp-prefixed logs with padded tag: "[2026-...][info][gc             ] GC(0) ..."
_GC_PAUSE_RE = re.compile(
    r"\[.*?\]\[info\]\[gc\s*\] GC\((\d+)\) .*?(\d+)([KMG])->(\d+)([KMG])\(\d+[KMG]\)"
)
# "[0.400s][info][gc,heap,exit] Heap at exit used 60M, capacity 200M"
_HEAP_EXIT_RE = re.compile(r"Heap at exit used (\d+)([KMG])")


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
    for m in _GC_PAUSE_RE.finditer(text):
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

    exit_match = _HEAP_EXIT_RE.search(text)
    if exit_match:
        exit_used = _to_bytes(int(exit_match.group(1)), exit_match.group(2))
        total += max(0, exit_used - prev_post)

    return GcLogParseResult(
        gc_count=len(events),
        total_alloc_bytes=total,
        peak_heap_bytes=peak,
    )


# ---------------------------------------------------------------------------
# C --alloc-stats output parser
# ---------------------------------------------------------------------------

# Xalan/luindex/lusearch style: "Allocation Statistics:" block with 8-bucket histogram
XALAN_MALLOC_CALLS_RE = re.compile(r"malloc calls:\s*(\d+)")
XALAN_TOTAL_BYTES_RE = re.compile(r"total bytes:\s*(\d+)")
XALAN_BUCKET_RE = re.compile(
    r"\s*(\d+)(?:-(\d+))?(\+?)\s*bytes:\s*(\d+)\s*allocations"
)
# Graphchi/sunflow/zxing style: atomic tracker one-liner
ATOMIC_TRACKER_RE = re.compile(
    r"alloc_track:\s*(\d+)\s*allocs,\s*(\d+)\s*bytes\s*total,\s*(\d+)\s*frees,\s*(\d+)\s*peak\s*bytes"
)
# Biojava style: key=value one-liner (no peak bytes field)
BIOJAVA_TRACKER_RE = re.compile(
    r"alloc_count=(\d+)\s+alloc_bytes=(\d+)\s+free_count=(\d+)"
)


@dataclass
class CAllocStatsResult:
    total_alloc_count: int
    total_alloc_bytes: int
    size_histogram: Optional[SizeHistogram]
    tracker_peak_bytes: Optional[int]


def parse_c_alloc_stats(text: str) -> CAllocStatsResult:
    """Parse --alloc-stats output.

    Supports three formats:
    - 'Allocation Statistics:' block (xalan/luindex/lusearch) with 8-bucket histogram
    - 'alloc_track: ...' one-liner (graphchi/sunflow/zxing) without histogram
    - 'alloc_count=N alloc_bytes=N free_count=N' one-liner (biojava) without peak bytes
    """
    atomic = ATOMIC_TRACKER_RE.search(text)
    if atomic and "Allocation Statistics:" not in text:
        return CAllocStatsResult(
            total_alloc_count=int(atomic.group(1)),
            total_alloc_bytes=int(atomic.group(2)),
            size_histogram=None,
            tracker_peak_bytes=int(atomic.group(4)),
        )

    biojava = BIOJAVA_TRACKER_RE.search(text)
    if biojava and "Allocation Statistics:" not in text:
        return CAllocStatsResult(
            total_alloc_count=int(biojava.group(1)),
            total_alloc_bytes=int(biojava.group(2)),
            size_histogram=None,
            tracker_peak_bytes=None,
        )

    mc = XALAN_MALLOC_CALLS_RE.search(text)
    tb = XALAN_TOTAL_BYTES_RE.search(text)
    if not mc or not tb:
        raise ValueError("No recognizable alloc-stats block found in input")

    # Parse 8-bucket histogram, regroup to 5 spec buckets
    le_16 = r17_32 = r33_64 = r65_128 = r129_256 = r257_512 = r513_1024 = r1025 = 0
    for m in XALAN_BUCKET_RE.finditer(text):
        lo = int(m.group(1))
        hi_str = m.group(2)
        plus = m.group(3)
        count = int(m.group(4))
        # Buckets: 0-16, 17-32, 33-64, 65-128, 129-256, 257-512, 513-1024, 1025+
        if lo == 0 and hi_str == "16":
            le_16 = count
        elif lo == 17 and hi_str == "32":
            r17_32 = count
        elif lo == 33 and hi_str == "64":
            r33_64 = count
        elif lo == 65 and hi_str == "128":
            r65_128 = count
        elif lo == 129 and hi_str == "256":
            r129_256 = count
        elif lo == 257 and hi_str == "512":
            r257_512 = count
        elif lo == 513 and hi_str == "1024":
            r513_1024 = count
        elif lo == 1025 and hi_str is None and plus == "+":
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
