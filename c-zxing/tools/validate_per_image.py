"""Per-image diff between Java oracle TSV and C output TSV.

Exit 0 only if C's outcomes are exactly equal to Java's on every image.
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Iterator


@dataclass(frozen=True)
class OracleRow:
    path: str
    status: str
    format: str
    text: str


_VALID_STATUSES = {"decoded", "not_found"}


def _unescape(s: str) -> str:
    out = []
    i = 0
    while i < len(s):
        c = s[i]
        if c == "\\" and i + 1 < len(s):
            nxt = s[i + 1]
            if nxt == "n":
                out.append("\n"); i += 2; continue
            if nxt == "t":
                out.append("\t"); i += 2; continue
            if nxt == "r":
                out.append("\r"); i += 2; continue
            if nxt == "\\":
                out.append("\\"); i += 2; continue
        out.append(c)
        i += 1
    return "".join(out)


def parse_oracle_tsv(path: Path) -> Iterator[OracleRow]:
    """Yield OracleRow objects from a TSV file. Raises on schema violations.

    Invalid UTF-8 bytes are replaced with U+FFFD (replacement char). This lets
    the diff tool measure C's (phase-0) charset-detection gap as WRONG_TEXT
    mismatches instead of crashing. Java's oracle is always strict UTF-8.
    """
    with open(path, "r", encoding="utf-8", errors="replace", newline="") as f:
        first = f.readline()
        if first.rstrip("\n") != "path\tstatus\tformat\ttext":
            raise ValueError(f"{path}: missing header 'path\\tstatus\\tformat\\ttext'")
        for line_no, raw in enumerate(f, start=2):
            if not raw.endswith("\n"):
                raise ValueError(f"{path}:{line_no}: line must end with LF")
            line = raw[:-1]
            parts = line.split("\t")
            if len(parts) != 4:
                raise ValueError(
                    f"{path}:{line_no}: expected 4 tab-separated fields, got {len(parts)}"
                )
            p, status, fmt, text = parts
            if status not in _VALID_STATUSES:
                raise ValueError(f"{path}:{line_no}: unknown status '{status}'")
            yield OracleRow(p, status, fmt, _unescape(text))


import enum
import sys
from collections import defaultdict
from typing import Union


class MismatchCategory(enum.Enum):
    MISSING_DECODE = "MISSING_DECODE"
    FALSE_POSITIVE = "FALSE_POSITIVE"
    WRONG_FORMAT   = "WRONG_FORMAT"
    WRONG_TEXT     = "WRONG_TEXT"


@dataclass(frozen=True)
class Mismatch:
    path: str
    category: MismatchCategory
    java_detail: str
    c_detail: str


def _group_by_path(rows: Iterable[OracleRow]) -> dict:
    g: dict = defaultdict(list)
    for r in rows:
        g[r.path].append(r)
    return g


def _outcome_key(rows: list) -> list:
    """Return sorted list of (format, text) tuples for decoded rows, or [] if not_found."""
    if len(rows) == 1 and rows[0].status == "not_found":
        return []
    return sorted((r.format, r.text) for r in rows if r.status == "decoded")


def diff_oracles(
    java: Union[Path, Iterable[OracleRow]],
    c:    Union[Path, Iterable[OracleRow]],
) -> Iterator[Mismatch]:
    """Yield a Mismatch for every image whose outcomes differ."""
    java_rows = list(parse_oracle_tsv(java)) if isinstance(java, Path) else list(java)
    c_rows    = list(parse_oracle_tsv(c))    if isinstance(c, Path)    else list(c)
    java_by   = _group_by_path(java_rows)
    c_by      = _group_by_path(c_rows)

    all_paths = sorted(set(java_by) | set(c_by))
    for p in all_paths:
        jk = _outcome_key(java_by.get(p, [OracleRow(p, "not_found", "", "")]))
        ck = _outcome_key(c_by.get(p,    [OracleRow(p, "not_found", "", "")]))
        if jk == ck:
            continue
        if jk and not ck:
            yield Mismatch(p, MismatchCategory.MISSING_DECODE, _detail(jk), _detail([]))
            continue
        if ck and not jk:
            yield Mismatch(p, MismatchCategory.FALSE_POSITIVE, _detail([]), _detail(ck))
            continue
        j_fmts = {f for f, _ in jk}
        c_fmts = {f for f, _ in ck}
        if j_fmts == c_fmts and len(jk) == len(ck):
            yield Mismatch(p, MismatchCategory.WRONG_TEXT, _detail(jk), _detail(ck))
        elif j_fmts != c_fmts and len(jk) == 1 and len(ck) == 1:
            yield Mismatch(p, MismatchCategory.WRONG_FORMAT, _detail(jk), _detail(ck))
        else:
            yield Mismatch(p, MismatchCategory.MISSING_DECODE, _detail(jk), _detail(ck))


def _detail(key: list) -> str:
    if not key:
        return "not_found"
    return "; ".join(f"{f}:{_truncate(t)}" for f, t in key)


def _truncate(s: str, n: int = 48) -> str:
    return s if len(s) <= n else s[:n - 1] + "…"


def summarize(mismatches: Iterable[Mismatch]) -> dict:
    out = {cat: 0 for cat in MismatchCategory}
    for m in mismatches:
        out[m.category] += 1
    return out


def _main(argv: list) -> int:
    import argparse
    ap = argparse.ArgumentParser(description="Diff C zxing TSV against Java oracle TSV.")
    ap.add_argument("--java",  required=True, help="Java oracle TSV (golden)")
    ap.add_argument("--c",     required=True, help="C emit-oracle TSV")
    ap.add_argument("--verbose", "-v", action="store_true",
                    help="Print one line per mismatch")
    args = ap.parse_args(argv)

    mismatches = list(diff_oracles(Path(args.java), Path(args.c)))
    summary = summarize(mismatches)
    total = sum(summary.values())

    if args.verbose:
        for m in mismatches:
            print(f"{m.category.value}\t{m.path}\tjava={m.java_detail}\tc={m.c_detail}")

    print(f"Total mismatches: {total}", file=sys.stderr)
    for cat, n in summary.items():
        print(f"  {cat.value:<18} {n}", file=sys.stderr)

    return 0 if total == 0 else 1


if __name__ == "__main__":
    sys.exit(_main(sys.argv[1:]))
