#!/usr/bin/env bash
# Verify c-zxing stdout digest matches DaCapo's expected digest for a given size.
# Usage: tools/verify_digest.sh <small|default>
#
# Exit codes:
#   0 - digests match
#   1 - digests differ (the normal case during phase 0; improves over phases 2-6)
#   2 - tooling error (binary missing, javac missing, etc.)
set -euo pipefail

SIZE="${1:?usage: verify_digest.sh <small|default>}"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ZXING_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
REPO_ROOT="$(cd "$ZXING_DIR/.." && pwd)"
DACAPO_JAR="$REPO_ROOT/dacapo-23.11-MR2-chopin.jar"
BINARY="$ZXING_DIR/zxing"

case "$SIZE" in
    small)   EXPECTED=04f4a7b47096581eb50cee952eef21eacf609a22 ;;
    default) EXPECTED=4d8f1787b6f99db19a391449fe5284ffc7a75541 ;;
    *) echo "unknown size: $SIZE" >&2; exit 2 ;;
esac

if [ ! -x "$BINARY" ]; then
    echo "ERROR: $BINARY not built. Run 'make -C c-zxing' first." >&2
    exit 2
fi
if [ ! -f "$DACAPO_JAR" ]; then
    echo "ERROR: $DACAPO_JAR not found." >&2
    exit 2
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
STDOUT="$TMP/stdout.log"

# Run C binary from c-zxing/ so relative input-dir path resolves. Capture
# stdout; drop stderr (phase 1 audits stray stderr; phase 0 just validates tool).
( cd "$ZXING_DIR" && "$BINARY" -s "$SIZE" ) > "$STDOUT" 2>/dev/null

COMPUTED_LINE="$(java -cp "$DACAPO_JAR" org.dacapo.harness.FileDigest -t "$STDOUT")"
COMPUTED="${COMPUTED_LINE##* }"  # last whitespace-separated field

echo "size=$SIZE expected=$EXPECTED computed=$COMPUTED"
if [ "$COMPUTED" = "$EXPECTED" ]; then
    echo "PASS"
    exit 0
else
    echo "FAIL (digest mismatch — expected for phase 0, resolves in phases 2-6)"
    exit 1
fi
