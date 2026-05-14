#!/usr/bin/env bash
# Usage: check_digest.sh <stdout_file> <golden_digest_file>
# Digest: DaCapo-compatible (SHA-1 of lines concatenated without any separator).
set -euo pipefail
in="$1"
gold="$2"
got="$(python3 -c "
import hashlib, sys
h = hashlib.sha1()
for ln in open('$in').read().splitlines():
    h.update(ln.encode())
print(h.hexdigest())
")"
exp="$(cat "$gold" | tr -d '[:space:]')"
if [[ "$got" != "$exp" ]]; then
    echo "DIGEST MISMATCH"
    echo "  got:      $got"
    echo "  expected: $exp"
    echo "  input:"
    cat "$in"
    exit 1
fi
echo "DIGEST OK ($got)"
