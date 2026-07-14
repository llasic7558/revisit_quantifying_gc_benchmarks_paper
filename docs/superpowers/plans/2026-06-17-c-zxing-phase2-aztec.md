# c-zxing Phase 2: Aztec Decoder Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the `decode_aztec.c` stub with a faithful port of ZXing's Aztec detector + decoder so the 37 Aztec images (`blackbox/aztec-1`, `blackbox/aztec-2`) match the Java oracle.

**Architecture:** This is a *translation* task, not a from-scratch design. The unit of truth is ZXing **Java 3.5.2** (`com.google.zxing.aztec.*`); zxing-cpp's `aztec/` may be consulted as a structural guide for the geometry only (decision D2). The unit of *verification* is the per-image oracle: a task is done when `validate_per_image.py` shows the targeted Aztec subset matches Java, including failures Java has. Do NOT invent decode logic — port the named methods and let the oracle catch divergence.

**Tech Stack:** C11, existing `reed_solomon.c` (extended to GF(2^4/6/8/10/12)), `bit_matrix.c`, the per-image oracle harness from Phase 0.

Spec: `docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md` §3.1, §5 Phase 2. Prereq: Phase 1b (binarizer gate) MUST be green.

**Java source to extract & read first** (from `javase-3.5.2-jar-with-dependencies.jar`; decompile or use ZXing 3.5.2 GitHub tag):
- `com.google.zxing.aztec.AztecReader`
- `com.google.zxing.aztec.detector.Detector`
- `com.google.zxing.aztec.decoder.Decoder`
- `com.google.zxing.aztec.AztecDetectorResult`
- `com.google.zxing.common.reedsolomon.{GenericGF, ReedSolomonDecoder}`

---

### Task 1: Establish the Aztec oracle subset and confirm it currently all-misses

**Files:**
- Create: `c-zxing/tools/aztec_subset.txt`

- [ ] **Step 1: Build the subset and the focused diff command**

Create `c-zxing/tools/aztec_subset.txt`:
```
blackbox/aztec-1
blackbox/aztec-2
```
Create a reusable focused-diff helper, `c-zxing/tools/diff_subset.sh`:
```bash
#!/usr/bin/env bash
# Usage: diff_subset.sh <subset-file>
# Runs C emit-oracle, diffs only paths under the listed prefixes against the
# default oracle, prints mismatch categories for that subset.
set -euo pipefail
cd "$(dirname "$0")/.."
SUBSET="$1"
./zxing -s default --emit-oracle-tsv /tmp/c_def.tsv >/dev/null
python3 - "$SUBSET" <<'PY'
import sys, subprocess
from pathlib import Path
sys.path.insert(0, "tools")
from validate_per_image import parse_oracle_tsv, diff_oracles, summarize
prefixes = [l.strip() for l in open(sys.argv[1]) if l.strip()]
def keep(rows): return [r for r in rows if any(r.path.startswith(p) for p in prefixes)]
j = keep(list(parse_oracle_tsv(Path("golden/default-oracle.tsv"))))
c = keep(list(parse_oracle_tsv(Path("/tmp/c_def.tsv"))))
ms = list(diff_oracles(iter(j), iter(c)))
s = summarize(ms)
for m in ms: print(m.category.value, m.path, "java=", m.java_detail, "c=", m.c_detail)
print("TOTAL", sum(s.values()), {k.value:v for k,v in s.items()})
PY
```
```bash
chmod +x benchmarks/c-zxing/tools/diff_subset.sh
```

- [ ] **Step 2: Run the baseline (failing) state**

Run:
```bash
cd benchmarks/c-zxing && make
bash tools/diff_subset.sh tools/aztec_subset.txt
```
Expected: ~37 `MISSING_DECODE` lines (every Aztec image), `TOTAL 37` (or whatever the oracle has for these dirs). This is the failing test this phase drives to 0.

- [ ] **Step 3: Commit the subset + helper**

```bash
git add c-zxing/tools/aztec_subset.txt c-zxing/tools/diff_subset.sh
git commit -m "test(zxing): Aztec oracle subset + focused-diff helper"
```

---

### Task 2: Extend Reed-Solomon to the Aztec Galois fields

Aztec uses GF(2^4) for the mode message and GF(2^{6,8,10,12}) for data, per layer count. Confirm which `reed_solomon.c` already supports and add the missing fields.

**Files:**
- Modify: `c-zxing/reed_solomon.c`, `c-zxing/zxing.h` (if GF descriptors are public)
- Reference: ZXing `GenericGF` static fields `AZTEC_PARAM` (GF 2^4, 0x13), `AZTEC_DATA_6` (0x43), `AZTEC_DATA_8` (== `DATA_MATRIX_FIELD_256`, 0x012D), `AZTEC_DATA_10` (0x409), `AZTEC_DATA_12` (0x1069).

- [ ] **Step 1: Inventory existing GF support**

Run: `grep -n "GenericGF\|0x011D\|0x012D\|generator\|gf_\|GaloisField\|primitive" benchmarks/c-zxing/reed_solomon.c | head -40`
Expected: shows what fields/primitives exist (QR/DataMatrix already need GF 2^8 0x011D / 0x012D). Identify which Aztec polynomials are missing.

- [ ] **Step 2: Write a unit test for an Aztec GF round-trip**

Add to `c-zxing/test_reed_solomon_main.c` a case that builds GF(2^4, primitive 0x13, generator base 1) and verifies a known encode/decode (use a vector from ZXing's `ReedSolomonTestCase` for the Aztec param field). Build the RS test:
```bash
grep -n "test_reed_solomon\|reed_solomon" benchmarks/c-zxing/Makefile
```
Run the existing RS test target to see the harness; mirror its style for the new GF(2^4) case.

- [ ] **Step 3: Add the missing GF descriptors**

In `reed_solomon.c`, add field initializers for each missing Aztec polynomial, matching ZXing's `(size, primitive, generatorBase)` exactly. Keep the existing public RS-decode entry point; add a parameter or variant so the Aztec decoder can select the field by `(bitsPerCodeword)`.

- [ ] **Step 4: Build & run the RS unit test**

Run: `make -C benchmarks/c-zxing <rs-test-target>` (the target found in Step 2)
Expected: the new GF(2^4) case PASSES.

- [ ] **Step 5: Commit**

```bash
git add c-zxing/reed_solomon.c c-zxing/test_reed_solomon_main.c c-zxing/zxing.h
git commit -m "feat(zxing): Reed-Solomon GF fields for Aztec (2^4/6/8/10/12)"
```

---

### Task 3: Port the Aztec detector

Translate `com.google.zxing.aztec.detector.Detector` → `aztec/aztec_detector.c`. This finds the central bullseye, reads the mode message ring, derives compact-vs-full + layer count + data-codeword count, and samples the grid into an oriented `BitMatrix`.

**Files:**
- Create: `c-zxing/aztec/aztec.h`, `c-zxing/aztec/aztec_detector.c`
- Modify: `c-zxing/CMakeLists.txt`, `c-zxing/Makefile` (compile `aztec/`)
- Reference Java methods to port 1:1: `Detector.detect()`, `getMatrixCenter()`, `getBullsEyeCorners()`, `extractParameters()`, `getRotation()`, `sampleGrid()`, `getColor()`, `isValidPoint()`.

- [ ] **Step 1: Define the internal interface**

Create `c-zxing/aztec/aztec.h`:
```c
#ifndef AZTEC_H
#define AZTEC_H
#include "../zxing.h"

typedef struct {
    BitMatrix *bits;     /* oriented, sampled data grid */
    bool compact;
    int nb_layers;
    int nb_datablocks;
    /* corner points omitted: only outcome matters, not ResultPoints */
} AztecDetectorResult;

/* Returns NULL if no Aztec symbol detected (matches Java returning via NotFoundException). */
AztecDetectorResult *aztec_detect(const BitMatrix *image, bool mirror);
void aztec_detector_result_free(AztecDetectorResult *r);

/* Decoder (Task 4). Returns malloc'd UTF-8 text or NULL. */
char *aztec_decode_bits(const AztecDetectorResult *ddr);

#endif
```

- [ ] **Step 2: Port the detector, method by method**

Translate each referenced Java method into `aztec_detector.c`, preserving control flow and integer arithmetic. Key fidelity points (these are where ports usually diverge):
  - `getBullsEyeCorners`: the ring-growing loop and the `isWhiteOrBlackRectangle` corner walk.
  - `extractParameters`: the mode-message bit extraction + GF(2^4) RS correction (use Task 2's field), then the compact/full layer + datablock decode.
  - `sampleGrid`: uses `DefaultGridSampler` — port the perspective sampling (`GridSampler.sampleGrid` with the 4-corner transform). Reuse any existing grid sampler in `decode_qr.c`/`decode_datamatrix.c` if present (`grep -n "sampleGrid\|GridSampler\|perspectiveTransform" benchmarks/c-zxing/*.c`).

- [ ] **Step 3: Build (decoder still stubbed)**

Temporarily make `aztec_decode_bits` return NULL so the module links. Run: `make -C benchmarks/c-zxing`
Expected: compiles and links.

- [ ] **Step 4: Commit the detector**

```bash
git add c-zxing/aztec/ c-zxing/CMakeLists.txt c-zxing/Makefile
git commit -m "feat(zxing): port Aztec detector (com.google.zxing.aztec.detector.Detector)"
```

---

### Task 4: Port the Aztec decoder

Translate `com.google.zxing.aztec.decoder.Decoder` → `aztec/aztec_decoder.c`: read data codewords from the oriented grid, RS-correct over the layer-appropriate GF, then run the Aztec high-level decode state machine (UPPER/LOWER/MIXED/PUNCT/DIGIT/BINARY shifts & latches).

**Files:**
- Create: `c-zxing/aztec/aztec_decoder.c`
- Reference: `Decoder.decode()`, `readCodewords()`, `correctBits()`, `getEncodedData()` (the table-driven shift/latch state machine), the `UPPER_TABLE`/`LOWER_TABLE`/`MIXED_TABLE`/`PUNCT_TABLE`/`DIGIT_TABLE` constants.

- [ ] **Step 1: Port the codeword reader + RS correction**

Translate `readCodewords` (bit packing per layer) and `correctBits` (selects GF by codeword bit-width: 6→GF64, 8→GF256, 10→GF1024, 12→GF4096; uses Task 2's RS). Preserve the `numDataCodewords` computation.

- [ ] **Step 2: Port the high-level decode tables and state machine**

Translate `getEncodedData` verbatim including the five lookup tables. This is pure table-driven string assembly — exactness here is what makes `text` match the oracle. Emit UTF-8 bytes; BINARY-shift bytes are passed through as raw bytes (the oracle stores them; Java uses ISO-8859-1 for the B/S high-level path — match `Decoder`'s exact charset handling, which for Aztec is bytes appended directly).

- [ ] **Step 3: Wire detector→decoder in the dispatcher**

Replace the body of `c-zxing/decode_aztec.c`:
```c
#include "zxing.h"
#include "aztec/aztec.h"

DecodeResult *decode_aztec(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;
    AztecDetectorResult *ddr = aztec_detect(matrix, false);
    if (!ddr) {
        ddr = aztec_detect(matrix, true);   /* mirrored, matches AztecReader's 2nd attempt */
        if (!ddr) return NULL;
    }
    char *text = aztec_decode_bits(ddr);
    aztec_detector_result_free(ddr);
    if (!text) return NULL;
    DecodeResult *r = result_create(FORMAT_AZTEC, text);  /* match existing result ctor */
    free(text);
    return r;
}
```
Verify `result_create`/`DecodeResult` construction against an existing decoder (`grep -n "result_create\|DecodeResult \*decode_qr" benchmarks/c-zxing/decode_qr.c`); use the same idiom.

- [ ] **Step 4: Build**

Run: `make -C benchmarks/c-zxing`
Expected: links with real Aztec path.

- [ ] **Step 5: Run the focused Aztec gate (the test)**

Run: `bash benchmarks/c-zxing/tools/diff_subset.sh benchmarks/c-zxing/tools/aztec_subset.txt`
Expected: `TOTAL 0`. If not, the printed `MISSING_DECODE`/`WRONG_TEXT` lines name the exact failing images — debug per image against the Java decoder (use `DumpBinarizer`-style intermediate dumps if needed, and compare to a single-image Java AztecReader run).

- [ ] **Step 6: Commit**

```bash
git add c-zxing/aztec/aztec_decoder.c c-zxing/decode_aztec.c
git commit -m "feat(zxing): port Aztec decoder; aztec-1/aztec-2 match Java oracle"
```

---

### Task 5: Confirm canonical reader ordering and no global regression

`multi_format_reader.c` already calls `decode_aztec` after DataMatrix (`multi_format_reader.c:46`). Confirm that position matches Java's `MultiFormatReader` canonical order (QR → DataMatrix → Aztec → PDF417 → MaxiCode for the 2D group) and that enabling Aztec did not create false positives elsewhere.

- [ ] **Step 1: Full fidelity run**

Run: `make -C benchmarks/c-zxing test-fidelity 2>&1 | tail -8`
Expected: default MISSING_DECODE dropped by ~37; FALSE_POSITIVE did **not** increase (Aztec detector must not fire on non-Aztec images — especially the `falsepositives*` dirs). If FALSE_POSITIVE rose, tighten `aztec_detect`'s bullseye-validity checks to match Java's rejection conditions.

- [ ] **Step 2: Record progress**

Append the new per-category mismatch counts to `c-zxing/golden/baseline-report-phase0.md` under `## Phase 2 (Aztec)`.

- [ ] **Step 3: Commit**

```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 2 exit — Aztec closes 37 missing decodes"
```

---

## Phase 2 Exit Criteria

- `diff_subset.sh aztec_subset.txt` → `TOTAL 0`.
- Default MISSING_DECODE reduced by the Aztec image count; FALSE_POSITIVE not increased.
- `make test-fidelity` runs clean; small still 1 mismatch.
