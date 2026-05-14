#!/usr/bin/env bash
# Build PatchedALS.jar — bundles PatchedALS.class alongside the full
# contents of graphchi-0.2.2.jar so we can invoke with a single -cp.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
BENCH_ROOT="$(cd "$HERE/../.." && pwd)"
JAR="$BENCH_ROOT/dacapo-23.11-MR2-chopin/jar/graphchi/graphchi-0.2.2.jar"
if [[ ! -f "$JAR" ]]; then
    echo "ERROR: $JAR not found"; exit 1
fi
WORK="$HERE/build"
rm -rf "$WORK"; mkdir -p "$WORK/classes"
cd "$WORK"

unzip -q "$JAR" -d extracted
# Copy the .java into the right package directory for javac.
mkdir -p src/edu/cmu/graphchi/apps
cp "$HERE/PatchedALS.java" src/edu/cmu/graphchi/apps/
javac -cp extracted -d classes src/edu/cmu/graphchi/apps/PatchedALS.java
cp -r extracted/* classes/
cd classes
rm -rf META-INF
jar cf "$HERE/PatchedALS.jar" .
echo "Built: $HERE/PatchedALS.jar ($(du -h "$HERE/PatchedALS.jar" | awk '{print $1}'))"
