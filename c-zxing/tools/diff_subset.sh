#!/usr/bin/env bash
# Usage: diff_subset.sh <subset-file>
# Runs C emit-oracle, diffs only paths under the listed prefixes against the
# default oracle, prints mismatch categories for that subset.
set -euo pipefail
cd "$(dirname "$0")/.."
SUBSET="$1"
./zxing -s default --emit-oracle-tsv /tmp/c_def.tsv >/dev/null
python3 - "$SUBSET" <<'PY'
import sys, subprocess
from pathlib import Path
sys.path.insert(0, "tools")
from validate_per_image import parse_oracle_tsv, diff_oracles, summarize
prefixes = [l.strip() for l in open(sys.argv[1]) if l.strip()]
def keep(rows): return [r for r in rows if any(r.path.startswith(p) for p in prefixes)]
j = keep(list(parse_oracle_tsv(Path("golden/default-oracle.tsv"))))
c = keep(list(parse_oracle_tsv(Path("/tmp/c_def.tsv"))))
ms = list(diff_oracles(iter(j), iter(c)))
s = summarize(ms)
for m in ms: print(m.category.value, m.path, "java=", m.java_detail, "c=", m.c_detail)
print("TOTAL", sum(s.values()), {k.value:v for k,v in s.items()})
PY
