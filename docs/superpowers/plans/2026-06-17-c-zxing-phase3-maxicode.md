# c-zxing Phase 3: MaxiCode Decoder Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the `decode_maxicode.c` stub with a faithful port of ZXing's MaxiCode reader + decoder so the 8 MaxiCode images (`blackbox/maxicode-1`) match the Java oracle.

**Architecture:** Translation task. Truth = ZXing **Java 3.5.2** `com.google.zxing.maxicode.*`; zxing-cpp `maxicode/` permitted as a structural guide for the hexagonal-grid sampling only (decision D2). Verification = the per-image MaxiCode oracle subset via `validate_per_image.py`. MaxiCode is fixed-geometry (33×30 hex grid → 18×18-ish logical), which makes it more tractable than Aztec: input geometry fully determines output, so zxing-cpp guidance is low-risk here.

**Tech Stack:** C11, `reed_solomon.c` (MaxiCode uses GF(2^6), primitive 0x43 — may already exist after Phase 2 Task 2), `bit_matrix.c`, Phase 0 oracle harness.

Spec: §3.1, §5 Phase 3. Prereq: Phase 1b green. Reuses `diff_subset.sh` from Phase 2.

**Java source to read first:**
- `com.google.zxing.maxicode.MaxiCodeReader` (the hexagon→bit sampling via `MATRIX_*` constants)
- `com.google.zxing.maxicode.decoder.{Decoder, BitMatrixParser, DecodedBitStreamParser}`

---

### Task 1: MaxiCode oracle subset + failing baseline

**Files:** Create `c-zxing/tools/maxicode_subset.txt`

- [ ] **Step 1:** Create `c-zxing/tools/maxicode_subset.txt`:
```
blackbox/maxicode-1
```

- [ ] **Step 2: Confirm the failing baseline**

Run:
```bash
cd benchmarks/c-zxing && make
bash tools/diff_subset.sh tools/maxicode_subset.txt
```
Expected: 8 `MISSING_DECODE`, `TOTAL 8`.

- [ ] **Step 3: Commit**
```bash
git add c-zxing/tools/maxicode_subset.txt
git commit -m "test(zxing): MaxiCode oracle subset"
```

---

### Task 2: Ensure GF(2^6) Reed-Solomon for MaxiCode

MaxiCode RS uses GF(2^6) primitive `0x43`. Phase 2 Task 2 likely added it (`AZTEC_DATA_6`). Confirm; add if missing.

**Files:** Modify `c-zxing/reed_solomon.c` (only if GF64 absent)

- [ ] **Step 1:** Run `grep -n "0x43\|GF.*64\|2\^6\|six" benchmarks/c-zxing/reed_solomon.c`. If GF(2^6, 0x43) exists, skip to Task 3. MaxiCode interleaves into error-correction sets (one for the 10 primary "even"/"odd" codewords using a different generator-degree than the secondary); note `Decoder.correctErrors` uses `ALL=0, EVEN=1, ODD=2` modes with distinct codeword splits.

- [ ] **Step 2 (if missing):** Add GF(2^6) descriptor matching `GenericGF.MAXICODE_FIELD_64`. Add a unit-test vector to `test_reed_solomon_main.c`, build, run.

- [ ] **Step 3:** Commit if changed:
```bash
git add c-zxing/reed_solomon.c c-zxing/test_reed_solomon_main.c
git commit -m "feat(zxing): GF(2^6) Reed-Solomon for MaxiCode"
```

---

### Task 3: Port the MaxiCode reader (hexagon sampling → BitMatrix)

Translate `MaxiCodeReader.getBitMatrix()`: it samples the 33×30 hexagonal module grid from the binarized image into a logical bit matrix using the fixed `MATRIX_WIDTH=30`, `MATRIX_HEIGHT=33` and the per-row x/y offset tables.

**Files:**
- Create: `c-zxing/maxicode/maxicode.h`, `c-zxing/maxicode/maxicode_reader.c`
- Modify: `c-zxing/CMakeLists.txt`, `c-zxing/Makefile`
- Reference: `MaxiCodeReader` static fields and `getBitMatrix(BitMatrix)` loop.

- [ ] **Step 1: Define interface** — `c-zxing/maxicode/maxicode.h`:
```c
#ifndef MAXICODE_H
#define MAXICODE_H
#include "../zxing.h"
/* Returns malloc'd UTF-8 text or NULL (Java NotFound -> NULL). */
char *maxicode_decode_matrix(const BitMatrix *image);
#endif
```

- [ ] **Step 2: Port `getBitMatrix`** into `maxicode_reader.c`, reproducing the exact module-center sampling. MaxiCode is fixed size; the reader does NOT do detection/perspective — it assumes the image is the cropped symbol and samples module centers. Match Java's enclosing-image dimension handling and the `ENCLOSING_*` constants.

- [ ] **Step 3: Build with decoder stubbed to NULL.** Run: `make -C benchmarks/c-zxing`. Expected: links.

- [ ] **Step 4: Commit**
```bash
git add c-zxing/maxicode/ c-zxing/CMakeLists.txt c-zxing/Makefile
git commit -m "feat(zxing): port MaxiCodeReader hexagon sampling"
```

---

### Task 4: Port the MaxiCode decoder (BitMatrixParser + DecodedBitStreamParser)

**Files:**
- Create: `c-zxing/maxicode/maxicode_decoder.c`
- Reference: `decoder.BitMatrixParser.readCodewords()`, `decoder.Decoder.{decode,correctErrors}`, `decoder.DecodedBitStreamParser.decode()` (the SET A–E shift/latch state machine + ECI + the structured-carrier-message modes 2–5).

- [ ] **Step 1: Port codeword extraction + RS correction** (`BitMatrixParser.readCodewords`, then `Decoder.correctErrors` with the ALL/EVEN/ODD split and GF(2^6)).

- [ ] **Step 2: Port `DecodedBitStreamParser.decode`** verbatim, including the `SHIFTA..SHIFTD`, `LATCHA/LATCHB`, `TWO_SHIFTA`, `THREE_SHIFTA`, `LOCK`, `ECI`, `NS`, `PAD`, `FS/GS/RS` handling and the SETS arrays. For benchmark images these are typically mode 4/5 text — but port the full table so `text` matches exactly.

- [ ] **Step 3: Wire the dispatcher** — replace `c-zxing/decode_maxicode.c`:
```c
#include "zxing.h"
#include "maxicode/maxicode.h"

DecodeResult *decode_maxicode(const BitMatrix *matrix, const DecodeHints *hints) {
    (void)hints;
    char *text = maxicode_decode_matrix(matrix);
    if (!text) return NULL;
    DecodeResult *r = result_create(FORMAT_MAXICODE, text);
    free(text);
    return r;
}
```
(Match `result_create` idiom as in Phase 2.)

- [ ] **Step 4: Build.** Run: `make -C benchmarks/c-zxing`. Expected: links.

- [ ] **Step 5: Run the focused gate.**

Run: `bash benchmarks/c-zxing/tools/diff_subset.sh benchmarks/c-zxing/tools/maxicode_subset.txt`
Expected: `TOTAL 0`. Debug per failing image against a single-image Java `MaxiCodeReader` run if any remain.

- [ ] **Step 6: Commit**
```bash
git add c-zxing/maxicode/maxicode_decoder.c c-zxing/decode_maxicode.c
git commit -m "feat(zxing): port MaxiCode decoder; maxicode-1 matches Java oracle"
```

---

### Task 5: Canonical order + no regression

`decode_maxicode` is called last in the 2D group (`multi_format_reader.c:50-51`), matching Java's canonical order. Confirm no new false positives.

- [ ] **Step 1:** Run `make -C benchmarks/c-zxing test-fidelity 2>&1 | tail -8`. Expected: MISSING_DECODE down by 8; FALSE_POSITIVE unchanged (MaxiCode reader is fixed-geometry, low false-positive risk, but verify on `falsepositives*`).

- [ ] **Step 2:** Append counts to `golden/baseline-report-phase0.md` under `## Phase 3 (MaxiCode)`. Commit:
```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 3 exit — MaxiCode closes 8 missing decodes"
```

---

## Phase 3 Exit Criteria

- `diff_subset.sh maxicode_subset.txt` → `TOTAL 0`.
- Default MISSING_DECODE down by 8; FALSE_POSITIVE not increased.
