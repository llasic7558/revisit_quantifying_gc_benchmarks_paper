#!/usr/bin/env bash
# run_java_avrora.sh — invoke bundled avrora.Main with consistent classpath.
#
# Usage:
#   run_java_avrora.sh <action-args...>
#
# The script resolves the avrora jar and data dir relative to the benchmarks
# root so callers can be run from any CWD. All args are passed through
# verbatim to avrora.Main, *after* a fixed prefix of defaults:
#
#   -input=elf -colors=false -banner=false
#
# These are required to make output deterministic enough for golden comparison
# (no ANSI escapes, no copyright banner).

set -euo pipefail

# Resolve benchmarks root (the directory containing this file's grand-grandparent).
SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
BENCH_ROOT="$( cd "$SCRIPT_DIR/../.." && pwd )"

JAR="$BENCH_ROOT/dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar"
if [[ ! -f "$JAR" ]]; then
    echo "ERROR: avrora jar not found at $JAR" >&2
    exit 1
fi

exec java -cp "$JAR" avrora.Main \
    -input=elf \
    -colors=false \
    -banner=false \
    "$@"
