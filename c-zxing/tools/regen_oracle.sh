#!/usr/bin/env bash
# Regenerate a golden oracle TSV. Idempotent; uses UTF-8 locale pinning.
# Usage: tools/regen_oracle.sh <small|default>
set -euo pipefail

SIZE="${1:?usage: regen_oracle.sh <small|default>}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ZXING_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
DACAPO="$(cd "$ZXING_DIR/../dacapo-23.11-MR2-chopin" && pwd)"
ZXING_JAR="$DACAPO/jar/zxing/javase-3.5.2-jar-with-dependencies.jar"
DATA_ROOT="$DACAPO/dat/zxing"

case "$SIZE" in
    small)   CORPUS="$DATA_ROOT/benchmark" ;;
    default) CORPUS="$DATA_ROOT" ;;
    *) echo "unknown size: $SIZE (use small or default)" >&2; exit 2 ;;
esac

OUT="$ZXING_DIR/golden/$SIZE-oracle.tsv"
CLASSES="$(mktemp -d)"
trap 'rm -rf "$CLASSES"' EXIT

javac -cp "$ZXING_JAR" -d "$CLASSES" "$SCRIPT_DIR/gen_java_oracle.java"

mkdir -p "$ZXING_DIR/golden"
java \
    -Dfile.encoding=UTF-8 \
    -Duser.language=en \
    -Duser.country=US \
    -cp "$ZXING_JAR:$CLASSES" \
    GenJavaOracle \
    "$CORPUS" \
    "$OUT" \
    "$DATA_ROOT"

echo "Wrote $OUT ($(wc -l < "$OUT") lines)"
