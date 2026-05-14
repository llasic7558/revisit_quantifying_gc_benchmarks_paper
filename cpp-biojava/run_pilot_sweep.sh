#!/usr/bin/env bash
# Run the cpp-biojava pilot sweep on the Linux measurement host.
#
# Usage (on the Linux host):
#   cd benchmarks && bash cpp-biojava/run_pilot_sweep.sh
#
# Produces two JSONL files under perf_harness/results/<timestamp>/
# and an aggregated summary alongside them.
set -euo pipefail

cd "$(dirname "$0")/.."

echo "=== Building C + C++ targets ==="
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

echo "=== Setting up data symlinks ==="
(cd c-biojava && make setup-data)
ln -sfn ../../c-biojava/data cpp-biojava/a1/data
ln -sfn ../../c-biojava/data cpp-biojava/a3/data
mkdir -p cpp-biojava/a1/scratch cpp-biojava/a3/scratch

echo "=== Correctness gate (must pass before measurement) ==="
(cd cpp-biojava/a1 && pytest -q test_biojava_a1_equivalence.py)
(cd cpp-biojava/a3 && pytest -q test_biojava_a3_equivalence.py)

echo "=== Primary sweep (A1 / A3 / C, 5 trials, small+default) ==="
python3 -m perf_harness.run_harness \
    --benchmarks biojava,biojava-cpp-a1,biojava-cpp-a3 \
    --size default --trials 5 \
    --output-dir perf_harness/results/cpp_pilot_primary

echo "=== Opt sensitivity (A1/A3 at O0/O3, glibc only) ==="
python3 -m perf_harness.run_harness \
    --benchmarks biojava-cpp-a1-O0,biojava-cpp-a1-O3,biojava-cpp-a3-O0,biojava-cpp-a3-O3 \
    --size default --trials 5 \
    --output-dir perf_harness/results/cpp_pilot_opt

echo "=== Aggregation ==="
latest_primary=$(ls -td perf_harness/results/cpp_pilot_primary/*/ | head -1)
latest_opt=$(ls -td perf_harness/results/cpp_pilot_opt/*/ | head -1)
python3 -m perf_harness.aggregate "${latest_primary}/raw.jsonl" \
    > "${latest_primary}/summary.txt" || true
python3 -m perf_harness.aggregate "${latest_opt}/raw.jsonl" \
    > "${latest_opt}/summary.txt" || true

echo ""
echo "Done."
echo "  Primary JSONL:  ${latest_primary}/raw.jsonl"
echo "  Primary summary: ${latest_primary}/summary.txt"
echo "  Opt JSONL:      ${latest_opt}/raw.jsonl"
echo "  Opt summary:    ${latest_opt}/summary.txt"
