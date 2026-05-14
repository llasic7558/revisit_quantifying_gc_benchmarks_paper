#!/usr/bin/env bash
# cpp-luindex/perf_harness/run_search_bench.sh
#
# Search throughput benchmark for cpp-lusearch vs the Java reference
# (DumpTopDocs). Operates on an EXISTING index (built externally — e.g.
# by run_index_bench.sh).
#
# Emits a TSV to stdout, one row per (tool, iteration). Iteration 0 is
# warmup; the consumer drops it and computes the median over 1..N.
#
# Usage:
#   run_search_bench.sh <index-dir> [tool=both|cpp|java] [N_warmup] [N_measure]
set -euo pipefail

if [ "$#" -lt 1 ]; then
    echo "Usage: $0 <index-dir> [tool=both|cpp|java] [N_warmup] [N_measure]" >&2
    exit 2
fi

INDEX_DIR="$1"
TOOL_SEL="${2:-both}"
N_WARMUP="${3:-1}"
N_MEASURE="${4:-3}"

if [ ! -d "${INDEX_DIR}" ]; then
    echo "ERROR: index dir not found: ${INDEX_DIR}" >&2
    exit 1
fi

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "${REPO_ROOT}"

LUCENE_LIB="${REPO_ROOT}/dacapo-23.11-MR2-chopin/jar/lib/lucene"
JAVA_REF_OUT="${REPO_ROOT}/cpp-luindex/java_reference/out"
JAVA_REF_BUILD="${REPO_ROOT}/cpp-luindex/java_reference/build.sh"
QUERIES_DIR="${REPO_ROOT}/c-lusearch/data/queries"
JAVA_QUERIES_FILE="${REPO_ROOT}/cpp-luindex/test_fixtures/queries_phase9.txt"

# Resolve cpp binary (Release preferred, Debug fallback).
CPP_BIN="${REPO_ROOT}/build-release/cpp-lusearch/cpp_lusearch"
if [ ! -x "${CPP_BIN}" ]; then
    CPP_BIN_FALLBACK="${REPO_ROOT}/build/cpp-lusearch/cpp_lusearch"
    if [ -x "${CPP_BIN_FALLBACK}" ]; then
        echo "WARN: build-release/cpp-lusearch/cpp_lusearch missing; falling back to build/ (Debug)." >&2
        CPP_BIN="${CPP_BIN_FALLBACK}"
    else
        echo "ERROR: cpp_lusearch binary not found at build-release/ or build/." >&2
        exit 1
    fi
fi

# Auto-build Java reference if classes are missing.
if [ ! -f "${JAVA_REF_OUT}/DumpTopDocs.class" ]; then
    echo "INFO: Java reference classes missing; running ${JAVA_REF_BUILD}" >&2
    bash "${JAVA_REF_BUILD}" >&2
fi

if [ ! -d "${QUERIES_DIR}" ]; then
    echo "ERROR: cpp queries dir missing: ${QUERIES_DIR}" >&2
    exit 1
fi
if [ ! -f "${JAVA_QUERIES_FILE}" ]; then
    echo "ERROR: java queries file missing: ${JAVA_QUERIES_FILE}" >&2
    exit 1
fi

NUM_QUERIES_CPP=$(ls "${QUERIES_DIR}" | wc -l | tr -d ' ')
NUM_QUERIES_JAVA=$(wc -l < "${JAVA_QUERIES_FILE}" | tr -d ' ')

# Java classpath.
JAVA_CP="${JAVA_REF_OUT}"
for jar in "${LUCENE_LIB}"/*.jar; do
    JAVA_CP="${JAVA_CP}:${jar}"
done

TOTAL=$((N_WARMUP + N_MEASURE))

printf 'tool\titeration\twallclock_seconds\tnum_queries\toutput_size_kb\n'

run_iteration() {
    local tool="$1"
    local iter="$2"
    local out_path
    local t_start t_end wall size_kb

    if [ "${tool}" = "java" ]; then
        out_path="/tmp/bench_search_java_${iter}.tsv"
        rm -f "${out_path}"
        t_start=$(date +%s.%N)
        if ! java -cp "${JAVA_CP}" DumpTopDocs "${INDEX_DIR}" "${JAVA_QUERIES_FILE}" "${out_path}" >&2; then
            echo "ERROR: java iteration ${iter} failed" >&2
            return 1
        fi
        t_end=$(date +%s.%N)
        size_kb=$(du -k "${out_path}" | awk '{print $1}')
        local nq="${NUM_QUERIES_JAVA}"
    elif [ "${tool}" = "cpp" ]; then
        out_path="/tmp/bench_search_cpp_${iter}"
        rm -rf "${out_path}"
        mkdir -p "${out_path}"
        t_start=$(date +%s.%N)
        if ! "${CPP_BIN}" -i "${INDEX_DIR}" --queries "${QUERIES_DIR}" --field contents -q 2048 -t 1 -o "${out_path}" >&2; then
            echo "ERROR: cpp iteration ${iter} failed" >&2
            return 1
        fi
        t_end=$(date +%s.%N)
        size_kb=$(du -sk "${out_path}" | awk '{print $1}')
        local nq="${NUM_QUERIES_CPP}"
    else
        echo "ERROR: unknown tool '${tool}'" >&2
        return 2
    fi
    wall=$(awk -v s="${t_start}" -v e="${t_end}" 'BEGIN { printf "%.6f", e - s }')

    printf '%s\t%d\t%s\t%d\t%s\n' \
        "${tool}" "${iter}" "${wall}" "${nq}" "${size_kb}"
}

case "${TOOL_SEL}" in
    both)  TOOLS=(java cpp) ;;
    java)  TOOLS=(java) ;;
    cpp)   TOOLS=(cpp) ;;
    *) echo "ERROR: unknown tool selector '${TOOL_SEL}'" >&2; exit 2 ;;
esac

for tool in "${TOOLS[@]}"; do
    for ((i=0; i<TOTAL; ++i)); do
        run_iteration "${tool}" "${i}"
    done
done
