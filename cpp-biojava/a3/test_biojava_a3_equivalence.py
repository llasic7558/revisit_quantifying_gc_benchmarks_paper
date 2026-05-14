"""Cross-language equivalence for cpp-biojava A3c vs DaCapo BioJava AAProperties.

Reuses c-biojava's golden files (which are from the Java reference jar).
Confirms the A3 port is byte-identical to Java at small/default (large marked slow).
"""

import gzip
import pathlib
import subprocess
import pytest

ROOT = pathlib.Path(__file__).parent
BIN  = ROOT / "biojava_a3"
SCR  = ROOT / "scratch"
GOLD = ROOT / ".." / ".." / "c-biojava" / "golden"


def _run(size, out_rel):
    SCR.mkdir(exist_ok=True)
    out = SCR / out_rel
    subprocess.check_call([str(BIN), "-s", size, "-o", str(out)],
                          cwd=ROOT, stdout=subprocess.DEVNULL)
    return out


def _golden_bytes(size):
    plain = GOLD / f"biojava_{size}.out"
    gz    = GOLD / f"biojava_{size}.out.gz"
    if plain.exists():
        return plain.read_bytes()
    if gz.exists():
        return gzip.decompress(gz.read_bytes())
    raise FileNotFoundError(f"no golden for {size}")


def _compare(got_path, expected_bytes, label):
    got = got_path.read_bytes()
    if got == expected_bytes:
        return
    n = min(len(got), len(expected_bytes))
    off = next((i for i in range(n) if got[i] != expected_bytes[i]), n)
    line_no = got[:off].count(b"\n") + 1
    line_start = got.rfind(b"\n", 0, off) + 1
    line_end_g = got.find(b"\n", off)
    line_end_e = expected_bytes.find(b"\n", off)
    if line_end_g == -1: line_end_g = len(got)
    if line_end_e == -1: line_end_e = len(expected_bytes)
    raise AssertionError(
        f"[{label}] diverge at byte {off} line {line_no}:\n"
        f"  got :  {got[line_start:line_end_g]!r}\n"
        f"  want:  {expected_bytes[line_start:line_end_e]!r}\n"
        f"  got bytes: {len(got)}, expected bytes: {len(expected_bytes)}"
    )


def test_small():
    out = _run("small", "eq_small.out")
    _compare(out, _golden_bytes("small"), "small")


def test_default():
    out = _run("default", "eq_default.out")
    _compare(out, _golden_bytes("default"), "default")


@pytest.mark.slow
def test_large():
    out = _run("large", "eq_large.out")
    _compare(out, _golden_bytes("large"), "large")


def test_determinism_small():
    a = _run("small", "det_a.out").read_bytes()
    b = _run("small", "det_b.out").read_bytes()
    assert a == b, "small run not byte-deterministic"


if __name__ == "__main__":
    import sys
    sys.exit(subprocess.call(["pytest", "-v", __file__]))
