#!/usr/bin/env bash
# cpp-lusearch/test_fixtures/build_fixture.sh
#
# Regenerate the dacapo_small fixture.  Run from the repo root:
#
#   cd /path/to/benchmarks
#   bash cpp-lusearch/test_fixtures/build_fixture.sh
#
# What it builds:
#   cpp-lusearch/test_fixtures/dacapo_small/       -- Lucene 9.4.2 index (6000 docs)
#   cpp-lusearch/test_fixtures/dacapo_small.queries.txt -- 2048 terms (8 × 256)
#   cpp-lusearch/test_fixtures/dacapo_small.java.expected.tsv -- Java BM25 reference
#
# The index is copied directly from DaCapo's pre-extracted data directory
# (dacapo-23.11-MR2-chopin/dat/lusearch/index-default/).  It was originally
# built by the DaCapo luindex benchmark (Lucene 9.4.2 format, single segment).
#
# Requires:
#   - dacapo-23.11-MR2-chopin/  extracted next to this script's repo root
#   - Java 11+
#   - javac / java on PATH

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
FIXTURES="$ROOT/cpp-lusearch/test_fixtures"
DACAPO_DATA="$ROOT/dacapo-23.11-MR2-chopin/dat"
LUCENE_JARS="$ROOT/dacapo-23.11-MR2-chopin/jar/lib/lucene"
LUCENE_CP="$LUCENE_JARS/lucene-core-9.7.0-SNAPSHOT.jar:$LUCENE_JARS/lucene-backward-codecs-9.7.0-SNAPSHOT.jar"

# ── Step 1: index ─────────────────────────────────────────────────────────────
# Source: DaCapo's pre-built index-default/ (Lucene94 codec, 6000 docs, 8.7 MB).
echo "[1/3] Copying DaCapo lusearch index..."
mkdir -p "$FIXTURES/dacapo_small"
cp -r "$DACAPO_DATA/lusearch/index-default/." "$FIXTURES/dacapo_small/"
echo "      -> $FIXTURES/dacapo_small/ ($(du -sh "$FIXTURES/dacapo_small" | cut -f1))"

# ── Step 2: query set ─────────────────────────────────────────────────────────
# DaCapo small size uses 8 query sets × 256 terms = 2048 terms.
echo "[2/3] Building query set (8 × 256 terms)..."
for i in $(seq -f "%04g" 0 7); do
    cat "$DACAPO_DATA/lusearch/queries/query${i}.txt"
done > "$FIXTURES/dacapo_small.queries.txt"
echo "      -> $(wc -l < "$FIXTURES/dacapo_small.queries.txt") terms written"

# ── Step 3: Java reference ───────────────────────────────────────────────────
echo "[3/3] Compiling and running Java BM25 reference (Lucene 9.7.0)..."
javac -cp "$LUCENE_CP" -d "$FIXTURES" "$FIXTURES/RunLusearchReference.java"
java  -cp "$LUCENE_CP:$FIXTURES" RunLusearchReference \
      "$FIXTURES/dacapo_small" \
      "$FIXTURES/dacapo_small.queries.txt" \
      10 \
      > "$FIXTURES/dacapo_small.java.expected.tsv"
echo "      -> $(wc -l < "$FIXTURES/dacapo_small.java.expected.tsv") rows written"

echo ""
echo "Fixture ready.  Summary:"
echo "  index:    $FIXTURES/dacapo_small/  ($(du -sh "$FIXTURES/dacapo_small" | cut -f1))"
echo "  queries:  $FIXTURES/dacapo_small.queries.txt"
echo "  expected: $FIXTURES/dacapo_small.java.expected.tsv"
