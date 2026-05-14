#!/usr/bin/env bash
set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR"

SIZE="${1:-small}"
ITERS="${2:-3}"
THREADS="${3:-1}"

DACAPO_JAR="../dacapo-23.11-MR2-chopin.jar"

if [ ! -f zxing ]; then
    make -s
fi

echo "=== C zxing ($SIZE, $ITERS iterations, $THREADS threads) ==="
time ./zxing -s "$SIZE" -n "$ITERS" -t "$THREADS"

echo ""
echo "=== Java DaCapo zxing ($SIZE, $ITERS iterations, $THREADS threads) ==="
time java -Ddacapo.zxing.threads="$THREADS" -jar "$DACAPO_JAR" zxing -s "$SIZE" -n "$ITERS"
