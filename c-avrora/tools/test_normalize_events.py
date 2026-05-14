"""Unit tests for normalize_events.py (Phase 1 best-effort)."""
import subprocess
import sys
from pathlib import Path

SCRIPT = Path(__file__).parent / "normalize_events.py"


def run(stdin: str) -> str:
    result = subprocess.run(
        [sys.executable, str(SCRIPT)],
        input=stdin,
        capture_output=True,
        text=True,
        check=True,
    )
    return result.stdout


def test_empty_input_produces_header_only():
    out = run("")
    assert out.strip() == "# c-avrora tier-B event stream v1 (Phase 1 best-effort)"


def test_strips_banner_and_rules():
    raw = """\
Loading foo.elf...OK
=={ LED events }===============================================================
Node          Time   Event
------------------------------------------------------------------------------
   0          2376  off off on
   0          2378  on  off on
==============================================================================
Simulated time: 7372 cycles
"""
    out = run(raw)
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert "Node          Time   Event" in body
    assert "   0          2376  off off on" in body
    assert "   0          2378  on  off on" in body
    # Banner / rules should be dropped
    for ln in body:
        assert not ln.startswith("=")
        assert not ln.startswith("-----")
        assert "Loading" not in ln
        assert "Simulated time" not in ln
