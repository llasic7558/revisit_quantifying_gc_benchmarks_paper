#!/usr/bin/env bash
# tools/check_golden.sh — Phase 1 minimal golden check.
# Builds the binary, runs it on each .fo file in golden/, and byte-compares
# the output PDF against golden/<basename>.pdf.
#
# Phase 7 expands this to 54 files plus stage dumps.

set -euo pipefail
cd "$(dirname "$0")/.."

if [ ! -d golden ] || [ -z "$(ls golden/*.pdf 2>/dev/null || true)" ]; then
    echo "no golden files yet — skipping"
    exit 0
fi

mkdir -p scratch
fail=0
for golden in golden/*.pdf; do
    name="$(basename "$golden" .pdf)"
    src="data/${name}.fo"
    if [ ! -f "$src" ]; then
        echo "  SKIP $name (no source)"
        continue
    fi
    ./fop --input "$src" --output-dir scratch >/dev/null 2>&1
    if cmp -s "scratch/${name}.pdf" "$golden"; then
        echo "  OK   $name"
    else
        echo "  FAIL $name"
        cmp "scratch/${name}.pdf" "$golden" | head -5 || true
        fail=$((fail + 1))
    fi
done

if [ "$fail" -gt 0 ]; then
    echo
    echo "$fail golden mismatches"
    exit 1
fi
echo "all golden files match"
