#!/usr/bin/env bash
# Build opt × allocator × ASan variants for all C benchmark ports.
# Idempotent: re-running only rebuilds what's missing.
set -uo pipefail

BENCHMARKS=(c-luindex c-lusearch c-sunflow c-xalan c-h2 c-graphchi c-biojava c-zxing c-pmd)
OPTS=(O0 O1 O2 O3)
ALLOCS=(glibc mimalloc jemalloc)

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

failures=()
for b in "${BENCHMARKS[@]}"; do
  echo "=== building variants for $b ==="
  if ! (cd "$b" && make opt-variants); then
    failures+=("$b")
  fi
done

# Inventory expected vs present.
echo
echo "=== variant inventory ==="
missing=0
for b in "${BENCHMARKS[@]}"; do
  name="${b#c-}"
  for opt in "${OPTS[@]}"; do
    for alloc in "${ALLOCS[@]}"; do
      f="$b/${name}_${opt}_${alloc}"
      [[ -x "$f" ]] || { echo "MISSING $f"; ((missing++)); }
    done
    f="$b/${name}_${opt}_asan"
    [[ -x "$f" ]] || { echo "MISSING $f"; ((missing++)); }
  done
  f="$b/${name}_asan_correctness"
  [[ -x "$f" ]] || { echo "MISSING $f"; ((missing++)); }
done

# Equivalence tests on -O3 (catches miscompiles).
echo
echo "=== running equivalence tests on -O3 (excluding zxing/pmd which lack one) ==="
TEST_BENCHES=(c-luindex c-lusearch c-sunflow c-xalan c-h2 c-graphchi c-biojava)
for b in "${TEST_BENCHES[@]}"; do
  name="${b#c-}"
  test_file="$b/test_${name}_equivalence.py"
  if [[ -f "$test_file" ]]; then
    BINARY="./${name}_O3_glibc" pytest "$test_file" -v -x --tb=short || \
      failures+=("$b@O3-equivalence")
  fi
done

if (( missing > 0 )); then
  echo
  echo "WARN: $missing binaries missing"
fi
if (( ${#failures[@]} > 0 )); then
  echo
  echo "FAIL: ${#failures[@]} build/test failures: ${failures[*]}"
  exit 1
fi
echo "ALL OK"
