#!/usr/bin/env python3
"""normalize_trace.py — canonicalize tier-A instruction traces.

Reads the raw output of `avrora.Main -monitors=trace` on stdin and writes
a per-node canonical trace on stdout:

    # c-avrora tier-A trace v1
    # fields: cycles pc mnemonic operands
    <cycles> 0x<pc-4hex> <mnemonic> <operands>

Per amendment A1-A7 in the plan, avrora's disassembler output is trusted
as canonical. The normalizer only:

  1. Extracts lines between "Simulation events" and the closing horizontal
     rule / "Trace results" block.
  2. Parses the 4-column raw format:
         <node> <cycles> 0x<pc>: <rest>
  3. Filters to the requested --node.
  4. Emits `<cycles> 0x<pc> <rest>` (rest preserved verbatim).
  5. Truncates to --max-instructions.

The C tracer is responsible for producing mnemonics and operands that
match avrora's disassembler byte-for-byte (decimal numerics, space after
comma, avrora mnemonic naming — see plan amendment A3).
"""

from __future__ import annotations

import argparse
import re
import sys

HEADER = [
    "# c-avrora tier-A trace v1",
    "# fields: cycles pc mnemonic operands",
]

# Section markers in avrora's stdout.
SIM_EVENTS_START = re.compile(r"^={2,}\{\s*Simulation events\s*\}={2,}")
SIM_EVENTS_END = re.compile(r"^={5,}$")
TRACE_RESULTS = re.compile(r"^={2,}\{\s*Trace results")

# Raw line format: "   <node>     <cycles>  0x<pc>: <rest>"
LINE = re.compile(r"^\s*(\d+)\s+(\d+)\s+0x([0-9a-fA-F]+):\s*(.*?)\s*$")


def main() -> int:
    p = argparse.ArgumentParser(description="Canonicalize tier-A trace output")
    p.add_argument("--node", required=True, type=int, help="Filter to this mote id")
    p.add_argument(
        "--max-instructions",
        type=int,
        required=True,
        help="Truncate to this many body lines",
    )
    args = p.parse_args()

    out_lines = list(HEADER)
    in_section = False
    body_count = 0

    for raw in sys.stdin:
        raw = raw.rstrip("\n")
        if not in_section:
            if SIM_EVENTS_START.match(raw):
                in_section = True
            continue
        if TRACE_RESULTS.match(raw):
            break
        if SIM_EVENTS_END.match(raw) and body_count > 0:
            break

        m = LINE.match(raw)
        if not m:
            continue
        node = int(m.group(1))
        if node != args.node:
            continue
        cycles = int(m.group(2))
        pc = m.group(3).zfill(4)
        rest = m.group(4)

        out_lines.append(f"{cycles} 0x{pc} {rest}")
        body_count += 1
        if body_count >= args.max_instructions:
            break

    sys.stdout.write("\n".join(out_lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
