"""Parse DaCapo Harness stderr lines for iteration timings."""
from __future__ import annotations

import re
from dataclasses import dataclass, field


WARMUP_RE = re.compile(r"completed warmup \d+ in (\d+) msec")
FINAL_PASSED_RE = re.compile(r"PASSED in (\d+) msec")
FINAL_FAILED_RE = re.compile(r"FAILED in (\d+) msec")


@dataclass
class DacapoResult:
    warmup_msec: list[int] = field(default_factory=list)
    final_msec: int | None = None
    passed: bool | None = None  # None if no DaCapo banner found at all


def parse_dacapo_stderr(text: str) -> DacapoResult:
    result = DacapoResult()
    for line in text.splitlines():
        if m := WARMUP_RE.search(line):
            result.warmup_msec.append(int(m.group(1)))
            continue
        if m := FINAL_PASSED_RE.search(line):
            result.final_msec = int(m.group(1))
            result.passed = True
            continue
        if m := FINAL_FAILED_RE.search(line):
            result.final_msec = int(m.group(1))
            result.passed = False
    return result
