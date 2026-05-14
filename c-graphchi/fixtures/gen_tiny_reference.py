#!/usr/bin/env python3
"""Generate a reference factor matrix for fixtures/tiny.mm under the same
constants the C engine uses (D=20, lambda=0.065, niters=5, seed=42 with
java.util.Random sequence). Writes tiny_factors_seed42.txt with one double
per line in hex-float format (round-trips through C strtod exactly).

This reference uses a DIFFERENT solve path (numpy.linalg.solve) than
the C engine (vendored Cholesky), so a 1e-9 match is meaningful."""

import numpy as np

D = 20
LAMBDA = 0.065
NITERS = 5

class JRandom:
    def __init__(self, seed):
        self.state = (seed ^ 0x5DEECE66D) & ((1 << 48) - 1)
    def _next(self, bits):
        self.state = (self.state * 0x5DEECE66D + 0xB) & ((1 << 48) - 1)
        return self.state >> (48 - bits)
    def next_double(self):
        return ((self._next(26) << 27) | self._next(27)) / float(1 << 53)

def load_mm(path):
    with open(path) as f:
        lines = [ln for ln in f if not ln.startswith('%')]
    nr, nc, nz = map(int, lines[0].split())
    edges = []
    for ln in lines[1:nz+1]:
        parts = ln.split()
        edges.append((int(parts[0])-1, int(parts[1])-1, float(parts[2])))
    return nr, nc, edges

def main():
    NL, NR, edges = load_mm("fixtures/tiny.mm")
    N = NL + NR
    edges = [(s, NL + d, w) for (s, d, w) in edges]

    r = JRandom(42)
    F = np.empty((N, D), dtype=np.float64)
    for v in range(N):
        for d in range(D):
            F[v, d] = r.next_double()

    adj = [[] for _ in range(N)]
    for (s, d, w) in edges:
        adj[s].append((d, w))
        adj[d].append((s, w))

    for it in range(NITERS):
        for v in range(N):
            ed = adj[v]
            if not ed:
                continue
            XtX = np.zeros((D, D), dtype=np.float64)
            Xty = np.zeros(D, dtype=np.float64)
            for (n, w) in ed:
                nf = F[n]
                XtX += np.outer(nf, nf)
                Xty += w * nf
            XtX += LAMBDA * len(ed) * np.eye(D)
            try:
                F[v] = np.linalg.solve(XtX, Xty)
            except np.linalg.LinAlgError:
                pass

    with open("fixtures/tiny_factors_seed42.txt", "w") as f:
        for v in range(N):
            for d in range(D):
                f.write(float(F[v, d]).hex() + "\n")

if __name__ == "__main__":
    main()
