#!/bin/bash
# benchmark.sh — Head-to-head comparison: C xalan vs Java DaCapo xalan
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DACAPO_JAR="$SCRIPT_DIR/../dacapo-23.11-MR2-chopin.jar"

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

echo "============================================"
echo "  C xalan vs Java DaCapo xalan"
echo "  Size: $SIZE  Iterations: $ITERS  Threads: $THREADS"
echo "============================================"
echo ""

echo "=== C xalan ==="
cd "$SCRIPT_DIR"
time ./xalan -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "=== Java DaCapo xalan (G1GC) ==="
time java -XX:+UseG1GC -jar "$DACAPO_JAR" xalan -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "============================================"
echo "  Done. Compare elapsed times above."
echo "============================================"
