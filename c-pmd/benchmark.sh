#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DACAPO_JAR="$SCRIPT_DIR/../dacapo-23.11-MR2-chopin.jar"

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

echo "============================================"
echo "  C pmd vs Java DaCapo pmd"
echo "  Size: $SIZE  Iterations: $ITERS  Threads: $THREADS"
echo "============================================"
echo ""

echo "=== C pmd ==="
cd "$SCRIPT_DIR"
time ./pmd -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""

echo "=== Java DaCapo pmd (G1GC) ==="
time java -XX:+UseG1GC -jar "$DACAPO_JAR" pmd -s "$SIZE" -n "$ITERS" -t "$THREADS"
echo ""
