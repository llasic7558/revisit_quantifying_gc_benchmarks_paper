"""Shared validity checks for benchmark result rows."""
from __future__ import annotations

import re
from typing import Any


_DACAPO_FAILED_RE = re.compile(r"===== DaCapo .+ FAILED(?: in \d+ msec)? =====")

_JAVA_FAILURE_MARKERS = (
    "OutOfMemoryError",
    "java.lang.OutOfMemoryError",
    "GC overhead limit exceeded",
)


def combined_output(row: dict[str, Any]) -> str:
    """Return the retained stdout/stderr tails as one searchable string."""
    return f"{row.get('stdout_tail') or ''}\n{row.get('stderr_tail') or ''}"


def has_hidden_java_failure(row: dict[str, Any]) -> bool:
    """Detect Java failures that can still exit with code 0.

    Some DaCapo benchmarks throw OOME in worker threads but the JVM exits 0.
    Treat those rows as invalid even if the raw subprocess status says "ok".
    """
    if row.get("lang") != "java" and not str(row.get("config", "")).startswith("java-"):
        return False
    text = combined_output(row)
    return any(marker in text for marker in _JAVA_FAILURE_MARKERS) or bool(
        _DACAPO_FAILED_RE.search(text)
    )


def effective_status(row: dict[str, Any]) -> str:
    """Return the status consumers should use for analysis."""
    if row.get("status") == "ok" and has_hidden_java_failure(row):
        return "crashed"
    return str(row.get("status", "unknown"))


def is_effective_ok(row: dict[str, Any]) -> bool:
    return effective_status(row) == "ok"
