"""Cross-check c-graphchi against DaCapo's gated stdout digest and against
its own RMSE golden.

Note: the patched Java reference jar cannot serve as a deterministic RMSE
reference because GraphChi-Java uses non-deterministic parallel updates.
See c-graphchi/reference-java/README.md for the full rationale."""
import hashlib
import subprocess
from pathlib import Path

import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
CGC = REPO_ROOT / "c-graphchi"


def _need_binary():
    if not (CGC / "graphchi").exists():
        pytest.skip("c-graphchi not built (run `make` in c-graphchi/)")


def _dacapo_digest(text: str) -> str:
    """DaCapo-style digest: SHA-1 of lines concatenated without separators."""
    h = hashlib.sha1()
    for ln in text.splitlines():
        h.update(ln.encode())
    return h.hexdigest()


@pytest.mark.parametrize("size,expected", [
    ("small",   "6a08dea2a5b755413590be90c078c46371a918ba"),
    ("default", "126f6aeacab78c149301e53aad35bd5bfead5686"),
])
def test_graphchi_dacapo_stdout_digest(size, expected):
    """c-graphchi's stdout reproduces DaCapo's gated digest exactly."""
    _need_binary()
    out = subprocess.run([str(CGC / "graphchi"), "-s", size],
                         check=True, capture_output=True, text=True, cwd=str(CGC))
    got = _dacapo_digest(out.stdout)
    assert got == expected, f"size={size}: got={got} expected={expected}\nstdout:\n{out.stdout}"


@pytest.mark.parametrize("size", ["small", "default"])
def test_graphchi_rmse_matches_own_golden(size):
    """Single-threaded c-graphchi with seed=42 matches its committed RMSE golden."""
    _need_binary()
    tsv_path = CGC / "scratch" / f"rmse_eq_{size}.tsv"
    tsv_path.parent.mkdir(exist_ok=True)
    subprocess.run([str(CGC / "graphchi"), "-s", size, "--seed", "42",
                    "-t", "1", "--dump-rmse", str(tsv_path)],
                   check=True, cwd=str(CGC))

    def parse(p):
        out = []
        for ln in Path(p).read_text().splitlines():
            ln = ln.strip()
            if not ln or ln.startswith("iter"): continue
            a, b = ln.split("\t")
            out.append((int(a), float(b)))
        return out

    got  = parse(tsv_path)
    gold = parse(CGC / "golden" / f"rmse_{size}.txt")
    assert len(got) == len(gold) == 5
    for (gi, gv), (hi, hv) in zip(got, gold):
        assert gi == hi
        rel = abs(gv - hv) / max(abs(hv), 1e-12)
        assert rel < 1e-9, f"size={size} iter={gi}: got={gv:.10g} gold={hv:.10g}"


def test_graphchi_self_determinism_small():
    """Two single-threaded runs with the same seed produce byte-identical factors."""
    _need_binary()
    scratch = CGC / "scratch"
    scratch.mkdir(exist_ok=True)
    for tag in ("run1", "run2"):
        subprocess.run([str(CGC / "graphchi"), "-s", "small", "--seed", "42",
                        "-t", "1", "--write-factors", f"scratch/eq_{tag}"],
                       check=True, cwd=str(CGC))
    for kind in ("U", "M"):
        a = (scratch / f"eq_run1_{kind}.mm").read_bytes()
        b = (scratch / f"eq_run2_{kind}.mm").read_bytes()
        assert a == b, f"{kind} factor matrices differ across runs"


def test_graphchi_rmse_sanity_small():
    """RMSE should be monotonically decreasing and in [0.5, 2.0] for small."""
    _need_binary()
    tsv = CGC / "scratch" / "rmse_sanity_small.tsv"
    tsv.parent.mkdir(exist_ok=True)
    subprocess.run([str(CGC / "graphchi"), "-s", "small", "--seed", "42",
                    "-t", "1", "--dump-rmse", str(tsv)],
                   check=True, cwd=str(CGC))
    vals = []
    for ln in tsv.read_text().splitlines():
        if not ln.strip() or ln.startswith("iter"): continue
        vals.append(float(ln.split("\t")[1]))
    assert 0.5 <= vals[-1] <= 2.0, f"final RMSE {vals[-1]} out of [0.5, 2.0]"
    for i in range(1, len(vals)):
        assert vals[i] <= vals[i-1] + 1e-9, f"RMSE increased at iter {i}: {vals}"
