"""cpp-graphchi equivalence gates.

Mirrors perf_harness/tests/test_graphchi_equivalence.py but for the C++ port:
  1. DaCapo stdout digest (small + default).
  2. RMSE matches cpp-graphchi's own committed golden (determinism, tol 1e-9).
  3. RMSE cross-checks the independent C port's golden (tol 1e-6).
  4. Self-determinism of written factor matrices.
  5. RMSE sanity (monotone decreasing, final in [0.5, 2.0]).

Skips when the binary or DaCapo data is absent.
"""
import hashlib
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parent          # benchmarks/cpp-graphchi
BENCH = HERE.parent                              # benchmarks/
CGC = BENCH / "c-graphchi"
DATA = BENCH / "dacapo-23.11-MR2-chopin" / "dat" / "graphchi" / "netflix_mm_10K.2.intervalsjava"


def _bin():
    for cand in (BENCH / "build" / "cpp-graphchi" / "cpp_graphchi",
                 BENCH / "build-release" / "cpp-graphchi" / "cpp_graphchi"):
        if cand.exists():
            return cand
    pytest.skip("cpp_graphchi not built")


def _need_data():
    if not DATA.exists():
        pytest.skip(f"DaCapo graphchi data absent ({DATA})")


def _dacapo_digest(text: str) -> str:
    h = hashlib.sha1()
    for ln in text.splitlines():
        h.update(ln.encode())
    return h.hexdigest()


def _parse_rmse(p: Path):
    out = []
    for ln in Path(p).read_text().splitlines():
        ln = ln.strip()
        if not ln or ln.startswith("iter"):
            continue
        a, b = ln.split("\t")
        out.append((int(a), float(b)))
    return out


@pytest.mark.parametrize("size,expected", [
    ("small",   "6a08dea2a5b755413590be90c078c46371a918ba"),
    ("default", "126f6aeacab78c149301e53aad35bd5bfead5686"),
])
def test_dacapo_stdout_digest(size, expected):
    b = _bin(); _need_data()
    out = subprocess.run([str(b), "-s", size], check=True,
                         capture_output=True, text=True, cwd=str(HERE))
    got = _dacapo_digest(out.stdout)
    assert got == expected, f"size={size} got={got}\nstdout:\n{out.stdout}"


@pytest.mark.parametrize("size", ["small", "default"])
def test_rmse_matches_own_golden(size):
    b = _bin(); _need_data()
    tsv = HERE / "scratch" / f"rmse_own_{size}.tsv"
    tsv.parent.mkdir(exist_ok=True)
    subprocess.run([str(b), "-s", size, "--seed", "42", "-t", "1",
                    "--dump-rmse", str(tsv)], check=True, cwd=str(HERE))
    got = _parse_rmse(tsv)
    gold = _parse_rmse(HERE / "golden" / f"rmse_{size}.txt")
    assert len(got) == len(gold) == 5
    for (gi, gv), (hi, hv) in zip(got, gold):
        assert gi == hi
        assert abs(gv - hv) / max(abs(hv), 1e-12) < 1e-9, f"{size} iter {gi}: {gv} vs {hv}"


@pytest.mark.parametrize("size", ["small", "default"])
def test_rmse_cross_checks_c_port(size):
    b = _bin(); _need_data()
    cgold = CGC / "golden" / f"rmse_{size}.txt"
    if not cgold.exists():
        pytest.skip(f"c-graphchi golden absent ({cgold})")
    got = _parse_rmse(HERE / "golden" / f"rmse_{size}.txt")
    gold = _parse_rmse(cgold)
    assert len(got) == len(gold) == 5
    for (gi, gv), (_, hv) in zip(got, gold):
        assert abs(gv - hv) / max(abs(hv), 1e-12) < 1e-6, \
            f"C++ vs C mismatch {size} iter {gi}: {gv} vs {hv}"


def test_self_determinism_small():
    b = _bin(); _need_data()
    scratch = HERE / "scratch"; scratch.mkdir(exist_ok=True)
    for tag in ("run1", "run2"):
        subprocess.run([str(b), "-s", "small", "--seed", "42", "-t", "1",
                        "--write-factors", str(scratch / f"eq_{tag}")],
                       check=True, cwd=str(HERE))
    for kind in ("U", "M"):
        a = (scratch / f"eq_run1_{kind}.mm").read_bytes()
        c = (scratch / f"eq_run2_{kind}.mm").read_bytes()
        assert a == c, f"{kind} factor matrices differ across runs"


def test_rmse_sanity_small():
    b = _bin(); _need_data()
    tsv = HERE / "scratch" / "rmse_sanity_small.tsv"
    tsv.parent.mkdir(exist_ok=True)
    subprocess.run([str(b), "-s", "small", "--seed", "42", "-t", "1",
                    "--dump-rmse", str(tsv)], check=True, cwd=str(HERE))
    vals = [v for _, v in _parse_rmse(tsv)]
    assert 0.5 <= vals[-1] <= 2.0, f"final RMSE {vals[-1]} out of [0.5,2.0]"
    for i in range(1, len(vals)):
        assert vals[i] <= vals[i-1] + 1e-9, f"RMSE increased at iter {i}: {vals}"
