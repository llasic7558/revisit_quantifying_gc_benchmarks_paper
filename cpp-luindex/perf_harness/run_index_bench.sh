#!/usr/bin/env bash
# cpp-luindex/perf_harness/run_index_bench.sh
#
# Indexing throughput benchmark for cpp-luindex vs the Java reference
# (DaCapoIndexBuilder). Emits a TSV to stdout with one row per
# (tool, iteration). Iteration 0 is warmup; the consumer drops it and
# computes the median over iterations 1..N.
#
# Usage:
#   run_index_bench.sh <corpus-name> [N_warmup] [N_measure]
#
# Corpus options:
#   smoke / small  -> enwiki-anarchism-abydos.md          (~500 docs)
#   intermediate   -> + enwiki-abydos-copleston.md        (~6000 docs)
#   default        -> + enwiki-1.txt + enwiki-2.txt       (~2.93M docs;
#                     reserved for Tier C — DO NOT actually run in T2)
#
# Notes:
#   * Java path uses DaCapoIndexBuilder which sets
#     TieredMergePolicy.setNoCFSRatio(0.0) but keeps DaCapo's default
#     merge policy. NoMergePolicy is FP-T6.
#   * The Release binary at build-release/ is preferred; falls back to
#     build/ Debug (with a stderr warning) if Release is missing.
set -euo pipefail

if [ "$#" -lt 1 ]; then
    echo "Usage: $0 <corpus-name> [N_warmup] [N_measure]" >&2
    echo "  corpus-name: smoke|small|intermediate|default" >&2
    exit 2
fi

CORPUS="$1"
N_WARMUP="${2:-1}"
N_MEASURE="${3:-3}"

# Paths are relative to repo root (= benchmarks/).
REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "${REPO_ROOT}"

LUINDEX_DAT="${REPO_ROOT}/dacapo-23.11-MR2-chopin/dat/luindex"
LUCENE_LIB="${REPO_ROOT}/dacapo-23.11-MR2-chopin/jar/lib/lucene"
JAVA_REF_OUT="${REPO_ROOT}/cpp-luindex/java_reference/out"
JAVA_REF_BUILD="${REPO_ROOT}/cpp-luindex/java_reference/build.sh"

# Resolve cpp binary (Release preferred, Debug fallback).
CPP_BIN="${REPO_ROOT}/build-release/cpp-luindex/cpp_luindex"
if [ ! -x "${CPP_BIN}" ]; then
    CPP_BIN_FALLBACK="${REPO_ROOT}/build/cpp-luindex/cpp_luindex"
    if [ -x "${CPP_BIN_FALLBACK}" ]; then
        echo "WARN: build-release/cpp-luindex/cpp_luindex missing; falling back to build/ (Debug)." >&2
        CPP_BIN="${CPP_BIN_FALLBACK}"
    else
        echo "ERROR: cpp_luindex binary not found at build-release/ or build/." >&2
        exit 1
    fi
fi

# Auto-build Java reference if classes are missing.
if [ ! -f "${JAVA_REF_OUT}/DaCapoIndexBuilder.class" ]; then
    echo "INFO: Java reference classes missing; running ${JAVA_REF_BUILD}" >&2
    bash "${JAVA_REF_BUILD}" >&2
fi

# Compose corpus file list.
case "${CORPUS}" in
    smoke|small)
        CORPUS_FILES=("${LUINDEX_DAT}/enwiki-anarchism-abydos.md")
        ;;
    intermediate)
        CORPUS_FILES=(
            "${LUINDEX_DAT}/enwiki-anarchism-abydos.md"
            "${LUINDEX_DAT}/enwiki-abydos-copleston.md"
        )
        ;;
    default)
        CORPUS_FILES=(
            "${LUINDEX_DAT}/enwiki-anarchism-abydos.md"
            "${LUINDEX_DAT}/enwiki-abydos-copleston.md"
            "${LUINDEX_DAT}/enwiki-1.txt"
            "${LUINDEX_DAT}/enwiki-2.txt"
        )
        ;;
    *)
        echo "ERROR: unknown corpus '${CORPUS}' (expected smoke|small|intermediate|default)" >&2
        exit 2
        ;;
esac

for f in "${CORPUS_FILES[@]}"; do
    if [ ! -f "${f}" ]; then
        echo "ERROR: corpus file missing: ${f}" >&2
        exit 1
    fi
done

# Count input docs (line count of all corpus files).
DOCS=0
for f in "${CORPUS_FILES[@]}"; do
    n=$(wc -l < "${f}")
    DOCS=$((DOCS + n))
done

# Java classpath.
JAVA_CP="${JAVA_REF_OUT}"
for jar in "${LUCENE_LIB}"/*.jar; do
    JAVA_CP="${JAVA_CP}:${jar}"
done

# Total iterations to run per tool: warmup + measure. Iteration 0 = warmup.
#
# NOTE (FP-T3): cpp_luindex grew an in-process `-n N` flag for DaCapo
# parity (see cpp-luindex/main.cpp). The harness does NOT pass `-n`; it
# performs warmup at the harness level instead, by running the binary
# multiple times with iter=0 dropped by the consumer. The cpp side has
# no JIT to amortize, so external iteration is sufficient and gives us
# clean per-iteration wallclock numbers (rather than one number that
# includes warmup). The `-n` flag exists primarily so cpp_luindex can be
# invoked DaCapo-style (`cpp_luindex -n 5 ...`) outside this harness.
TOTAL=$((N_WARMUP + N_MEASURE))

# Emit TSV header.
printf 'tool\tcorpus\titeration\twallclock_seconds\tdocs\tindex_size_mb\n'

run_iteration() {
    local tool="$1"
    local iter="$2"
    local out_dir="/tmp/bench_${tool}_${CORPUS}_${iter}"

    # Fresh index dir each iteration.
    rm -rf "${out_dir}"
    mkdir -p "${out_dir}"

    local t_start t_end wall
    t_start=$(date +%s.%N)
    if [ "${tool}" = "java" ]; then
        if ! java -cp "${JAVA_CP}" DaCapoIndexBuilder "${out_dir}" "${CORPUS_FILES[@]}" >&2; then
            echo "ERROR: java iteration ${iter} failed" >&2
            return 1
        fi
    elif [ "${tool}" = "cpp" ]; then
        if ! "${CPP_BIN}" --linedoc "${CORPUS_FILES[@]}" --output "${out_dir}" >&2; then
            echo "ERROR: cpp iteration ${iter} failed" >&2
            return 1
        fi
    else
        echo "ERROR: unknown tool '${tool}'" >&2
        return 2
    fi
    t_end=$(date +%s.%N)
    wall=$(awk -v s="${t_start}" -v e="${t_end}" 'BEGIN { printf "%.6f", e - s }')

    # Index size in MB (du -sm portable enough for macOS+Linux).
    local size_mb
    size_mb=$(du -sm "${out_dir}" | awk '{print $1}')

    printf '%s\t%s\t%d\t%s\t%d\t%s\n' \
        "${tool}" "${CORPUS}" "${iter}" "${wall}" "${DOCS}" "${size_mb}"
}

for tool in java cpp; do
    for ((i=0; i<TOTAL; ++i)); do
        run_iteration "${tool}" "${i}"
    done
done
