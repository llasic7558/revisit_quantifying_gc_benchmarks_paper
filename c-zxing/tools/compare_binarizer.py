#!/usr/bin/env python3
"""Compare C --dump-binarizer output against frozen Java dumps.

PNG images must be byte-identical to Java's HybridBinarizer. JPEG images are
allowed a tiny cell tolerance: stb_image's JPEG decoder differs from Java's
ImageIO (IDCT/chroma upsampling) by +/-1 luminance, which flips a handful of
near-threshold BitMatrix cells. That divergence is outcome-neutral and not
reproducible without replacing the JPEG decoder (see FIDELITY.md, Phase 1b
decision A, 2026-06-17). Exit 0 only if every PNG is exact and every JPEG is
within tolerance.
"""
import subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DATA = ROOT.parent / "dacapo-23.11-MR2-chopin" / "dat" / "zxing"
GOLD = ROOT / "golden" / "binarizer"
ZBIN = ROOT / "zxing"

# Max fraction of BitMatrix cells allowed to differ for lossy (JPEG) sources.
JPEG_CELL_TOLERANCE = 0.001  # 0.1%

def load(p: Path):
    lines = p.read_text().splitlines()
    w, h = map(int, lines[0].split())
    return w, h, lines[1:1 + h]

def main():
    subset = (HERE / "binarizer_subset.txt").read_text().split()
    fails = exact = 0
    for rel in subset:
        key = rel.replace("/", "_")
        out = Path(f"/tmp/cbin_{key}.txt")
        subprocess.run([str(ZBIN), "--dump-binarizer", str(DATA / rel), str(out)],
                       check=True)
        gw, gh, grows = load(GOLD / f"{key}.txt")
        cw, ch, crows = load(out)
        if (gw, gh) != (cw, ch):
            print(f"DIM  {rel}: java={gw}x{gh} c={cw}x{ch}"); fails += 1; continue
        diff = sum(1 for y in range(gh) for x in range(gw) if grows[y][x] != crows[y][x])
        if diff == 0:
            exact += 1
            continue
        is_lossy = rel.lower().endswith((".jpg", ".jpeg"))
        frac = diff / (gw * gh)
        if is_lossy and frac <= JPEG_CELL_TOLERANCE:
            print(f"OK(jpeg-tol) {rel}: {diff} cells ({frac*100:.3f}%) <= {JPEG_CELL_TOLERANCE*100:.3f}%")
            continue
        first = next((y for y in range(gh) if grows[y] != crows[y]))
        col = next(x for x in range(gw) if grows[first][x] != crows[first][x])
        print(f"CELL {rel}: {diff} cells ({frac*100:.3f}%), first diff at "
              f"({col},{first}) java={grows[first][col]} c={crows[first][col]}")
        fails += 1
    print(f"\n{exact}/{len(subset)} byte-identical; "
          f"{len(subset)-fails}/{len(subset)} within gate", file=sys.stderr)
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
