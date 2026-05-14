#!/usr/bin/env python3
"""normalize_events.py — canonicalize tier-B event streams (best effort).

Per plan amendment A8, avrora's bundled monitor names are `leds`, `packet`,
`interrupts`, `ioregs` — not the `timer/gpio/radio/adc` names the plan
originally assumed. In Phase 1 this normalizer is a pass-through that:

  1. Strips the copyright banner, load message, and horizontal rules.
  2. Preserves the rest verbatim.

Phase 2 revisits this and writes a real canonicalizer once the C
peripherals exist and we know what ordering guarantees Tier-B needs.

Header:
    # c-avrora tier-B event stream v1 (Phase 1 best-effort)
"""

from __future__ import annotations

import re
import sys

HEADER = [
    "# c-avrora tier-B event stream v1 (Phase 1 best-effort)",
]

# Noise lines we drop from the raw avrora output.
NOISE = re.compile(
    r"^(?:"
    r"Loading\s+.+\.\.\.(?:OK)?"    # "Loading foo.elf...OK"
    r"|={2,}.*={2,}$"                # "=={ section title }=="
    r"|-{5,}$"                       # horizontal rules
    r"|={5,}$"                       # closing rules
    r"|\s*$"                         # blank lines
    r"|Simulated time:.+$"          # simperf footer
    r")"
)


def main() -> int:
    out_lines = list(HEADER)
    for raw in sys.stdin:
        line = raw.rstrip("\n")
        if NOISE.match(line):
            continue
        out_lines.append(line)

    sys.stdout.write("\n".join(out_lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
