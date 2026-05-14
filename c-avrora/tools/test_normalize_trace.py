"""Unit tests for normalize_trace.py."""
import subprocess
import sys
from pathlib import Path

SCRIPT = Path(__file__).parent / "normalize_trace.py"


def run(stdin: str, args: list[str]) -> str:
    result = subprocess.run(
        [sys.executable, str(SCRIPT), *args],
        input=stdin,
        capture_output=True,
        text=True,
        check=True,
    )
    return result.stdout


def test_empty_input_produces_header_only():
    out = run("", ["--node", "0", "--max-instructions", "100"])
    lines = out.strip().splitlines()
    assert lines == [
        "# c-avrora tier-A trace v1",
        "# fields: cycles pc mnemonic operands",
    ]


def test_extracts_trace_section_only():
    raw = """\
Loading blah...OK
=={ Simulation events }=======================================================
Node          Time   Event
------------------------------------------------------------------------------
   0             0  0x0000: jmp 444
   0             3  0x0378: eor r1, r1
==============================================================================
Simulated time: 7 cycles
=={ Trace results for node 0 }================================================
Instructions executed: 2
"""
    out = run(raw, ["--node", "0", "--max-instructions", "100"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == [
        "0 0x0000 jmp 444",
        "3 0x0378 eor r1, r1",
    ]


def test_truncates_to_max_instructions():
    lines = [
        "=={ Simulation events }=======================================================",
        "Node          Time   Event",
        "------------------------------------------------------------------------------",
    ]
    for i in range(500):
        lines.append(f"   0          {i}  0x{i:04x}: nop ")
    lines.append("=============")
    raw = "\n".join(lines)
    out = run(raw, ["--node", "0", "--max-instructions", "10"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert len(body) == 10


def test_filters_by_node_id():
    raw = """\
=={ Simulation events }=======================================================
Node          Time   Event
------------------------------------------------------------------------------
   0             0  0x0000: jmp 444
   1             0  0x0000: jmp 444
   2             1  0x037A: eor r0, r0
   0             3  0x0378: eor r1, r1
   1             3  0x0378: eor r1, r1
=============
"""
    out_0 = run(raw, ["--node", "0", "--max-instructions", "100"])
    out_1 = run(raw, ["--node", "1", "--max-instructions", "100"])
    out_2 = run(raw, ["--node", "2", "--max-instructions", "100"])

    body_0 = [ln for ln in out_0.splitlines() if not ln.startswith("#")]
    body_1 = [ln for ln in out_1.splitlines() if not ln.startswith("#")]
    body_2 = [ln for ln in out_2.splitlines() if not ln.startswith("#")]

    assert body_0 == ["0 0x0000 jmp 444", "3 0x0378 eor r1, r1"]
    assert body_1 == ["0 0x0000 jmp 444", "3 0x0378 eor r1, r1"]
    assert body_2 == ["1 0x037A eor r0, r0"]


def test_preserves_operand_whitespace_and_case():
    # Avrora always emits "r<d>, <k>" (space after comma). Preserve it exactly.
    raw = """\
=={ Simulation events }=======================================================
Node          Time   Event
------------------------------------------------------------------------------
   0             5  0x037C: ldi r28, 255
=============
"""
    out = run(raw, ["--node", "0", "--max-instructions", "100"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == ["5 0x037C ldi r28, 255"]


def test_no_operand_instructions():
    raw = """\
=={ Simulation events }=======================================================
Node          Time   Event
------------------------------------------------------------------------------
   0             0  0x0100: nop
   0             1  0x0102: cli
=============
"""
    out = run(raw, ["--node", "0", "--max-instructions", "100"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == [
        "0 0x0100 nop",
        "1 0x0102 cli",
    ]
