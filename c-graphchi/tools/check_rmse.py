#!/usr/bin/env python3
"""Compare per-iteration RMSE TSV against a golden TSV.
Exit 0 if all iterations match within --tol relative tolerance, else 1."""
import argparse, sys

def load(path):
    out = []
    with open(path) as f:
        for ln in f:
            ln = ln.strip()
            if not ln or ln.startswith("#") or ln.startswith("iter"):
                continue
            parts = ln.split()
            out.append((int(parts[0]), float(parts[1])))
    return out

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("got")
    ap.add_argument("gold")
    ap.add_argument("--tol", type=float, default=1e-3)
    args = ap.parse_args()
    g = load(args.got)
    h = load(args.gold)
    if len(g) != len(h):
        print(f"ITER COUNT MISMATCH: got {len(g)} vs golden {len(h)}", file=sys.stderr)
        return 1
    fail = 0
    for (gi, gv), (hi, hv) in zip(g, h):
        rel = abs(gv - hv) / max(abs(hv), 1e-12)
        status = "OK" if rel <= args.tol else "FAIL"
        print(f"iter {gi}: got {gv:.6g} gold {hv:.6g} rel {rel:.3g} {status}")
        if rel > args.tol: fail += 1
    return 1 if fail else 0

sys.exit(main())
