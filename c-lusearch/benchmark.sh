#!/bin/bash
# benchmark.sh — Head-to-head comparison: C lusearch vs Java DaCapo lusearch
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DACAPO_JAR="$SCRIPT_DIR/../dacapo-23.11-MR2-chopin.jar"

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

echo "============================================"
echo "  C lusearch vs Java DaCapo lusearch"
echo "  Size: $SIZE  Iterations: $ITERS  Threads: $THREADS"
echo "============================================"
echo ""

# Ensure c-luindex index exists
if [ ! -f "$SCRIPT_DIR/../c-luindex/index/index.bin" ]; then
    echo "Building c-luindex index first..."
    cd "$SCRIPT_DIR/../c-luindex" && make -s && ./luindex -s "$SIZE"
    cd "$SCRIPT_DIR"
fi

echo "=== C lusearch ==="
cd "$SCRIPT_DIR"
time ./lusearch -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "=== Java DaCapo lusearch (G1GC) ==="
time java -XX:+UseG1GC -jar "$DACAPO_JAR" lusearch -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "============================================"
echo "  Done. Compare elapsed times above."
echo "============================================"
