# c-zxing Phase 6: Detection Robustness Hardening Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the residual ~280-image detection tail (after Phases 2–5) so `-s default` reaches **0 per-image mismatches** vs the Java oracle across all four categories: MISSING_DECODE, FALSE_POSITIVE, WRONG_FORMAT, WRONG_TEXT.

**Architecture:** This is a measurement-driven audit loop, not a single feature. After Phases 2–5 the remaining mismatches are attributable to *detection* (pass ordering, rotation/inversion retries, charset, false-positive rejection), not missing decoders. Each sub-milestone targets one `validate_per_image.py` category, fixes the smallest-root-cause first, and re-measures. Truth = ZXing **Java 3.5.2** `MultiFormatReader` / `OneDReader` / per-format decoders. **Re-baseline at the start** — the ~280 figure is arithmetic (`399 − 37 − 8 − 71 − 2 − 1`) and the real distribution after Phases 2–5 may differ.

**Tech Stack:** C11, `multi_format_reader.c`, `detector_1d.c`, the per-decoder `.c` files, `decode_qr.c` (charset), Phase 0 harness.

Spec: §2.3, §3.4, §5 Phase 6. Prereq: Phases 2,3,4,5 complete. Binarizer fidelity already gated in Phase 1b (so 6b is dropped).

---

## STATUS — 2026-07-02 (goal superseded; see note)

**Goal change:** the user decided (2026-07-01) that default-size zxing needs
**workload-equivalence**, NOT the byte-exact digest / 0-mismatch target this plan
was written against. The DaCapo default digest is a single all-or-nothing SHA-1
of the whole stdout; a faithful-but-approximate native detector can't be expected
to match it pixel-for-pixel on hundreds of perspective-distorted photos. So the
plan's Exit Criteria (Task 6 "0 mismatches", Task 7 "digest matches") are **no
longer the finish line.** Workload-equivalence is documented in `c-zxing/FIDELITY.md`
and is substantively met (see below). Small digest stays byte-exact throughout.

**Progress: default per-image mismatches 341 → 163** (started this phase at 341
after Phase 5). Current: MISSING_DECODE 83, FALSE_POSITIVE 12, WRONG_FORMAT 0,
WRONG_TEXT 68.

| Task | Status | Notes |
|---|---|---|
| 1 — re-baseline | ✅ done | committed `7bd6bc9` |
| 2 (6a) — pass ordering | ✅ effectively done | WRONG_FORMAT 3→**0**; achieved by making 1D use getBlackRow only and dropping the non-faithful hybrid-matrix/rotate/invert passes (not a literal reorder of the decoder list) |
| 3 (6c) — 1D row-scan | ✅ done | the bulk of the win: `findStartGuardPattern` alignment, UPC-E end guard, ITF end pattern, Code93 table, Code39 slide+quiet-zone, Code128 quiet zone. MISSING 226→~83 |
| 4 (6d) — false positives | ◑ partial | FP 38→**12**. Remaining: CODABAR 5, QR 3, RSS_14 2, DataMatrix 1, ITF 1 |
| 5 (6e) — WRONG_TEXT | ◑ partial | WT 74→**68**. `StringUtils.guessEncoding` NOT ported. Remaining: pdf417 ~50, qrcode-2 (Shift-JIS) 13, datamatrix-1 3 |
| 6 — drive to 0 | ✗ not met | 163 ≠ 0 (only relevant under the superseded exact-digest goal) |
| 7 — digest passes | ✗ not met | digest differs (only relevant under the superseded goal) |

**Extra work beyond the plan:** RSS-14 decoder ported (`74e01d8`) — it was a
stub, the one place C skipped a decode Java performs; this closed the last
workload gap (decode rate 70%→72%). PDF417 numeric compaction implemented
(`a1221df`).

**What "finishing" means now depends on which goal:**
- *Under workload-equivalence (current goal):* substantively DONE. No remaining
  place where C skips work Java does; residual 163 are post-detection RS/decode
  differences that still incur full pipeline work. Only open item: measure Java
  default-size allocation on Linux/perf (needs Linux hardware).
- *If exact-digest is ever revived:* Tasks 4, 5, 6, 7 remain, and they require
  large 2D work — PDF417 `ScanningDecoder` rewrite (~50 WRONG_TEXT), QR
  perspective grid-sampling accuracy + Shift-JIS `guessEncoding` (~13), DataMatrix
  detection, plus the residual false-positive rejections. These are the bulk of
  the remaining 163 and are **not** required for the paper.

---

### Task 1: Re-baseline and bucket the residual mismatches

**Files:** Create `c-zxing/tools/residual_report.sh`

- [ ] **Step 1: Produce the full categorized residual**

Run:
```bash
cd benchmarks/c-zxing && make
./zxing -s default --emit-oracle-tsv /tmp/c_def.tsv >/dev/null
python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_def.tsv -v \
  > /tmp/residual.txt 2>/tmp/residual_summary.txt
cat /tmp/residual_summary.txt
echo "--- by category x top directory ---"
awk -F'\t' '{split($2,a,"/"); print $1, a[1]"/"a[2]}' /tmp/residual.txt | sort | uniq -c | sort -rn | head -40
```
Expected: a category summary and a `category × directory` histogram showing where mismatches cluster. This drives the order of Tasks 2–6 (attack the largest cluster first).

- [ ] **Step 2: Save the re-baseline**

Append `/tmp/residual_summary.txt` and the histogram to `golden/baseline-report-phase0.md` under `## Phase 6 re-baseline`. Commit:
```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 6 re-baseline of residual detection mismatches"
```

---

### Task 2 (6a): TRY_HARDER pass-ordering audit

c-zxing's `multi_format_decode` (`multi_format_reader.c:32-77`) uses a hand-rolled pass order (1D global-histogram → 2D hybrid → 1D-on-hybrid → rotate90 → invert). Java's `MultiFormatReader.decodeInternal` + `OneDReader.doDecode` have a *specific* order that determines which format wins on ambiguous images — the root cause of most WRONG_FORMAT and some MISSING_DECODE.

**Files:** Modify `c-zxing/multi_format_reader.c`
**Reference:** `MultiFormatReader.decodeInternal`, the canonical format order (spec §3.4), `OneDReader.doDecode` (the row-stepping retry loop), `GenericMultiFormatReader` rotation behavior.

- [ ] **Step 1: Diff the control flow** — write down Java's exact order vs C's current order. Fix C so the per-format attempt order matches the canonical list: UPC_A→UPC_E→EAN_13→EAN_8→RSS_14→RSS_EXPANDED→CODE_39→CODE_93→CODE_128→ITF→CODABAR→QR→DATA_MATRIX→AZTEC→PDF_417→MAXICODE.

- [ ] **Step 2: Re-measure WRONG_FORMAT**

Run: `python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_def.tsv 2>&1 | grep WRONG_FORMAT` (after rebuild + re-emit).
Expected: WRONG_FORMAT count drops. Commit when it does:
```bash
git add c-zxing/multi_format_reader.c
git commit -m "fix(zxing): match Java MultiFormatReader canonical pass ordering (6a)"
```

---

### Task 3 (6c): 1D rotation/transpose retries

`detector_1d.c` must match `OneDReader.doDecode`'s row-stepping + the reader's rotation handling. Targets MISSING_DECODE on skewed/rotated 1D images.

**Files:** Modify `c-zxing/detector_1d.c`, `c-zxing/multi_format_reader.c`
**Reference:** `OneDReader.doDecode` (the `rowStep`, middle-out row iteration, both-directions `rowIsInverted`), `MultiFormatOneDReader`.

- [ ] **Step 1:** Port the exact `doDecode` row-iteration (start at middle, step outward by `max(1, height>>(try_harder?8:5))`, try each row both as-is and reversed). Ensure the rotate-90 path covers vertical 1D as Java does.

- [ ] **Step 2: Re-measure** the 1D directories' MISSING_DECODE (`upca*/upce*/ean*/code*/itf*/codabar*`). Commit when reduced:
```bash
git add c-zxing/detector_1d.c c-zxing/multi_format_reader.c
git commit -m "fix(zxing): match OneDReader.doDecode row-stepping + rotation (6c)"
```

---

### Task 4 (6d): False-positive rejection

The 55 FALSE_POSITIVE images (esp. `falsepositives-1/`, `falsepositives-2/`) are images Java correctly *declines*. C must reject them too. Each false positive breaks Gate B.

**Files:** Modify the offending decoder(s) identified by the diff.
**Reference:** Java's per-decoder validity checks (checksum/quiet-zone/ratio guards) that C may be skipping.

- [ ] **Step 1: List the false positives and their (wrong) format**

Run: `python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_def.tsv -v 2>/dev/null | grep FALSE_POSITIVE`
Expected: each line shows `c=<FORMAT>:<text>` — the format tells you which decoder is too permissive.

- [ ] **Step 2: Tighten the implicated decoder** — port the missing rejection condition from its Java class (common culprits: Code39/Codabar quiet-zone checks, ITF `validateQuietZone`, UPC/EAN checksum + `decodeEnd` guard, QR/DataMatrix format-info validity). Add a check only where Java has one; do not invent stricter rules than Java (that would convert FALSE_POSITIVE into MISSING_DECODE elsewhere).

- [ ] **Step 3: Re-measure** FALSE_POSITIVE → target 0, and confirm MISSING_DECODE did not rise on the same format's good images. Commit per decoder fixed:
```bash
git add c-zxing/decode_<format>.c
git commit -m "fix(zxing): reject <format> false positives to match Java (6d)"
```

---

### Task 5 (6e + charset): WRONG_TEXT — charset detection & decoder edge cases

WRONG_TEXT splits into (a) QR byte-mode charset (Java runs `StringUtils.guessEncoding`; C emits raw bytes → U+FFFD diffs) and (b) per-decoder text edge cases.

**Files:** Modify `c-zxing/decode_qr.c` (charset), plus per-decoder fixes as the diff dictates.
**Reference:** `com.google.zxing.common.StringUtils.guessEncoding` / `guessCharset`, `qrcode.decoder.DecodedBitStreamParser` byte-mode handling.

- [ ] **Step 1: List WRONG_TEXT cases**

Run: `python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_def.tsv -v 2>/dev/null | grep WRONG_TEXT`
Expected: lines showing `java=` vs `c=` text. Cluster by format.

- [ ] **Step 2: Port `StringUtils.guessEncoding`** — the heuristic (SHIFT_JIS vs ISO-8859-1 vs UTF-8 byte-pattern scoring, BOM check, default charset). Apply it in QR byte-mode and any decoder that currently emits raw bytes, so `text` is decoded to the same Unicode string Java produces, then serialized UTF-8 into the TSV.

- [ ] **Step 3: Fix residual per-decoder text edge cases** named by the diff (e.g. ECI handling, FNC1 separators, structured-append). Port the exact Java behavior per case.

- [ ] **Step 4: Re-measure** WRONG_TEXT → 0. Commit:
```bash
git add c-zxing/decode_qr.c c-zxing/<others>.c
git commit -m "fix(zxing): port StringUtils.guessEncoding + text edge cases (WRONG_TEXT -> 0)"
```

---

### Task 6: Drive total residual to zero (iterate)

- [ ] **Step 1: Re-run the categorized residual** (Task 1 Step 1 commands). For whatever category/cluster remains largest, return to the matching Task (2–5) and fix the next root cause. Repeat until:

```bash
./zxing -s default --emit-oracle-tsv /tmp/c_def.tsv >/dev/null
python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_def.tsv
echo "exit=$?"
```
Expected: `Total mismatches: 0`, `exit=0`.

- [ ] **Step 2: Commit the milestone**
```bash
git add -A c-zxing/
git commit -m "fix(zxing): default per-image mismatches reach 0 (Gate B)"
```

---

### Task 7: Confirm the default digest now passes (Gate A)

- [ ] **Step 1:** With 0 per-image mismatches, the decode *count* equals Java's, so the summary line should reproduce the digest.

Run: `bash benchmarks/c-zxing/tools/verify_digest.sh -s default 2>&1 | tail -5`
Expected: default digest MATCHES `4d8f1787b6f99db19a391449fe5284ffc7a75541`. If per-image is 0 but digest still differs, the divergence is in the summary-line bytes or count semantics → revisit Phase 1 Task 2 (trailing newline / file-vs-barcode count).

- [ ] **Step 2: Commit the re-baseline showing 0**
```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 6 exit — default 0 mismatches, Gate A digest passes"
```

---

## Phase 6 Exit Criteria

- `validate_per_image.py` at `-s default` → `Total mismatches: 0` (all four categories 0).
- `verify_digest.sh -s default` → `4d8f1787b6f99db19a391449fe5284ffc7a75541`.
- Small still 0 mismatches; small digest unchanged.
