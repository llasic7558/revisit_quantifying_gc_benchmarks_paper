#!/bin/bash
# benchmark.sh — Head-to-head comparison: C luindex vs Java DaCapo luindex
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DACAPO_JAR="$SCRIPT_DIR/../dacapo-23.11-MR2-chopin.jar"

SIZE="${1:-small}"
ITERS="${2:-3}"

echo "============================================"
echo "  C luindex vs Java DaCapo luindex"
echo "  Size: $SIZE  Iterations: $ITERS"
echo "============================================"
echo ""

echo "=== C luindex ==="
cd "$SCRIPT_DIR"
time ./luindex -s "$SIZE" -n "$ITERS"
echo ""

echo "=== Java DaCapo luindex (G1GC) ==="
time java -XX:+UseG1GC -jar "$DACAPO_JAR" luindex -s "$SIZE" -n "$ITERS" -t 1
echo ""

echo "============================================"
echo "  Done. Compare elapsed times above."
echo "============================================"
