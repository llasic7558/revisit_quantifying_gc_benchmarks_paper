#!/usr/bin/env bash
# Asserts -s small stdout matches the byte format that produces the passing
# DaCapo digest, and stderr is empty.
set -euo pipefail
cd "$(dirname "$0")"
make >/dev/null
./zxing -s small >/tmp/zx_s.out 2>/tmp/zx_s.err
# Expected text body (decode count comes from the small oracle = 18/22).
# Phase 1 Task 1 verified the passing digest uses a SINGLE trailing LF.
EXPECT_BODY=$'\nDecoded 18 files out of 22 successfully (81%)\n'
printf '%s' "$EXPECT_BODY" > /tmp/zx_expect.out
if ! cmp -s /tmp/zx_s.out /tmp/zx_expect.out; then
  echo "STDOUT MISMATCH:"; xxd /tmp/zx_s.out | tail -3
  echo "EXPECTED:";        xxd /tmp/zx_expect.out | tail -3
  exit 1
fi
[ -s /tmp/zx_s.err ] && { echo "STDERR NOT EMPTY:"; cat /tmp/zx_s.err; exit 1; }
echo "PASS: summary bytes + empty stderr"
