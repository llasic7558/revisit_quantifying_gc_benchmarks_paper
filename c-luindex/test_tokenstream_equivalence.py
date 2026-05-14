#!/usr/bin/env python3
"""Diff Java and C TokenStream dumps on the same input.
Usage: test_tokenstream_equivalence.py <input.txt> <fields: tso|tsmf|all>
"""
import os
import pathlib
import subprocess
import sys
import tempfile


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if r.returncode != 0:
        sys.stderr.write(f"FAIL: {' '.join(cmd)}\n{r.stderr}\n")
        sys.exit(2)
    return r


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: test_tokenstream_equivalence.py <input.txt> <fields>")
    inp, fields = sys.argv[1], sys.argv[2]
    here = pathlib.Path(__file__).parent.resolve()
    with tempfile.TemporaryDirectory() as td:
        j_out = os.path.join(td, "java.tsv")
        c_out = os.path.join(td, "c.tsv")
        run(
            ["java", "-cp", f".:lib/*", "LuceneTokenStreamDumper",
             inp, j_out, f"--fields={fields}"],
            cwd=here,
        )
        run(
            [str(here / "test_tokenstream_dump_main"), inp, c_out, f"--fields={fields}"],
        )
        diff = subprocess.run(
            ["diff", "-u", j_out, c_out], capture_output=True, text=True
        )
        if diff.returncode != 0:
            sys.stderr.write("DIVERGENCE (first 100 lines):\n")
            sys.stderr.write("\n".join(diff.stdout.splitlines()[:100]))
            sys.stderr.write("\n")
            sys.exit(1)
        print(f"EQUIVALENCE OK — {fields}: {inp}")


if __name__ == "__main__":
    main()
