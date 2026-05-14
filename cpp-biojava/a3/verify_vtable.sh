#!/usr/bin/env bash
# Confirm PeptidePropertiesImpl has a live vtable.  A3 measures the cost of
# virtual dispatch; if the compiler devirtualized all 10 virtuals, the vtable
# would be dead and the A3 premise would evaporate.
set -euo pipefail

BIN=${1:-./biojava_a3}
if ! command -v objdump >/dev/null 2>&1; then
    # macOS has no objdump by default; try nm as fallback
    if ! command -v nm >/dev/null 2>&1; then
        echo "SKIP: no objdump or nm available"; exit 0
    fi
    if nm "$BIN" 2>/dev/null | grep -q -E "_ZTV[0-9]+PeptidePropertiesImpl|vtable.*PeptidePropertiesImpl"; then
        echo "OK: vtable present (via nm)"; exit 0
    fi
    echo "FAIL: no vtable for PeptidePropertiesImpl (nm check)"; exit 1
fi

if objdump --syms "$BIN" 2>/dev/null | grep -q -E "vtable.*PeptidePropertiesImpl|_ZTV[0-9]+PeptidePropertiesImpl"; then
    echo "OK: vtable present"; exit 0
fi
echo "FAIL: no vtable for PeptidePropertiesImpl"; exit 1
