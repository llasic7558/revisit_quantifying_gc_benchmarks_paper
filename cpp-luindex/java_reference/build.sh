#!/usr/bin/env bash
# cpp-luindex/java_reference/build.sh
# Compile the Phase 9 Java reference tools against pinned Lucene 9.7.0-SNAPSHOT
# bundled in the DaCapo distribution (so versions match dacapo-luindex.jar exactly).
set -euo pipefail
cd "$(dirname "$0")"

REPO_ROOT="$(cd ../.. && pwd)"
LUCENE_LIB="${REPO_ROOT}/dacapo-23.11-MR2-chopin/jar/lib/lucene"

if [ ! -d "${LUCENE_LIB}" ]; then
    echo "ERROR: Lucene 9.7.0-SNAPSHOT jars not found at ${LUCENE_LIB}" >&2
    echo "Run: ./install_deps.sh --dacapo" >&2
    exit 1
fi

CP=$(printf '%s:' "${LUCENE_LIB}"/*.jar)
mkdir -p out
javac -d out -cp "${CP}" DaCapoIndexBuilder.java DumpTopDocs.java DumpTokens.java
echo "Built DaCapoIndexBuilder + DumpTopDocs + DumpTokens into $(pwd)/out"
