#!/usr/bin/env python3
"""Compare C --dump-binarizer output against frozen Java dumps.

Exit 0 only if every subset image's BitMatrix is byte-identical, else report
per-image first-divergence (dimensions or first mismatching cell) and exit 1.
"""
import subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DATA = ROOT.parent / "dacapo-23.11-MR2-chopin" / "dat" / "zxing"
GOLD = ROOT / "golden" / "binarizer"
ZBIN = ROOT / "zxing"

def load(p: Path):
    lines = p.read_text().splitlines()
    w, h = map(int, lines[0].split())
    return w, h, lines[1:1 + h]

def main():
    subset = (HERE / "binarizer_subset.txt").read_text().split()
    fails = 0
    for rel in subset:
        key = rel.replace("/", "_")
        gold = GOLD / f"{key}.txt"
        out = Path(f"/tmp/cbin_{key}.txt")
        subprocess.run([str(ZBIN), "--dump-binarizer", str(DATA / rel), str(out)],
                       check=True)
        gw, gh, grows = load(gold)
        cw, ch, crows = load(out)
        if (gw, gh) != (cw, ch):
            print(f"DIM  {rel}: java={gw}x{gh} c={cw}x{ch}"); fails += 1; continue
        bad = next((y for y in range(gh) if grows[y] != crows[y]), None)
        if bad is not None:
            col = next(x for x in range(gw) if grows[bad][x] != crows[bad][x])
            print(f"CELL {rel}: first diff at ({col},{bad}) java={grows[bad][col]} c={crows[bad][col]}")
            fails += 1
    print(f"\n{len(subset)-fails}/{len(subset)} images byte-identical", file=sys.stderr)
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
