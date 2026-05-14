#!/bin/bash
# benchmark.sh — Head-to-head comparison: C sunflow vs Java DaCapo sunflow
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DACAPO_JAR="$SCRIPT_DIR/../dacapo-23.11-MR2-chopin.jar"

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

echo "============================================"
echo "  C sunflow vs Java DaCapo sunflow"
echo "  Size: $SIZE  Iterations: $ITERS  Threads: $THREADS"
echo "============================================"
echo ""

echo "=== C sunflow ==="
cd "$SCRIPT_DIR"
time ./sunflow -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "=== Java DaCapo sunflow (G1GC) ==="
# DaCapo sunflow args: <resolution> <threads>
case "$SIZE" in
    small)   RES=32; DT=6 ;;
    default) RES=1024; DT=30 ;;
    large)   RES=4096; DT=80 ;;
    *) echo "Unknown size: $SIZE"; exit 1 ;;
esac
time java -XX:+UseG1GC -jar "$DACAPO_JAR" sunflow -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "============================================"
echo "  Done. Compare elapsed times above."
echo "============================================"
