# c-zxing Phase 5: Multi-Barcode Reader Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Support multiple barcodes per image so `multi-1`, `multi-qrcode-1`, and the `android-1/fail-2.jpg` two-code case (the one known small-size mismatch) match the Java oracle, which uses `GenericMultipleBarcodeReader`.

**Architecture:** Two coupled changes. (1) A *result list* return path: today `multi_format_decode` returns a single `DecodeResult*`; the oracle represents a multi-barcode image as N rows sorted by `(format, text)`, and `validate_per_image.py._outcome_key` already compares result *sets*. (2) A port of `com.google.zxing.multi.GenericMultipleBarcodeReader` + `qrcode.QRCodeMultiReader` that tiles/recurses the image to find every code. Truth = ZXing **Java 3.5.2** `com.google.zxing.multi.*`.

**Tech Stack:** C11, existing decoders, the `--emit-oracle-tsv` path in `zxing.c`, Phase 0 harness.

Spec: §2.2, §3.4, §5 Phase 5. Prereq: Phase 1b green (decoders themselves can be later, but the result-list plumbing is independent). This also closes the long-standing small-size known mismatch (`baseline-report-phase0.md` §small).

**Java source to read first:**
- `com.google.zxing.multi.GenericMultipleBarcodeReader.{decodeMultiple, doDecodeMultiple}`
- `com.google.zxing.multi.qrcode.QRCodeMultiReader` and `detector.MultiDetector`

---

### Task 1: Multi-result subset + failing baseline

**Files:** Create `c-zxing/tools/multi_subset.txt`

- [ ] **Step 1:** Identify the multi-barcode images in the oracle (paths with >1 decoded row):
```bash
cd benchmarks/c-zxing
tail -n +2 golden/default-oracle.tsv | cut -f1 | sort | uniq -d
```
Expected: lists paths Java emits multiple rows for (includes `benchmark/multi-1/*`, `benchmark/multi-qrcode-1/*`, `benchmark/android-1/fail-2.jpg`). Put their parent prefixes into `c-zxing/tools/multi_subset.txt`, e.g.:
```
benchmark/multi-1
benchmark/multi-qrcode-1
benchmark/android-1/fail-2.jpg
```

- [ ] **Step 2:** Run baseline:
```bash
bash tools/diff_subset.sh tools/multi_subset.txt
```
Expected: `MISSING_DECODE`/under-count mismatches on these (C returns ≤1 result). Record `TOTAL`.

- [ ] **Step 3:** Commit:
```bash
git add c-zxing/tools/multi_subset.txt
git commit -m "test(zxing): multi-barcode oracle subset"
```

---

### Task 2: Add a result-list type and a multi-result decode entry point

Introduce `DecodeResultList` without disturbing the single-result API used everywhere else.

**Files:**
- Modify: `c-zxing/zxing.h` (add list type + `multi_format_decode_multiple` prototype)
- Modify: `c-zxing/multi_format_reader.c`

- [ ] **Step 1: Add the list type to `zxing.h`**
```c
typedef struct {
    DecodeResult **items;   /* owned; freed by decode_result_list_free */
    int count;
    int capacity;
} DecodeResultList;

DecodeResultList *multi_format_decode_multiple(const LuminanceSource *src,
                                               const DecodeHints *hints);
void decode_result_list_free(DecodeResultList *list);
```

- [ ] **Step 2: Implement list helpers + the single-result fallback wrapper** in `multi_format_reader.c`:
```c
static void drl_add(DecodeResultList *l, DecodeResult *r) {
    if (l->count >= l->capacity) {
        l->capacity = l->capacity ? l->capacity * 2 : 4;
        l->items = realloc(l->items, l->capacity * sizeof(DecodeResult *));
    }
    l->items[l->count++] = r;
}

void decode_result_list_free(DecodeResultList *l) {
    if (!l) return;
    for (int i = 0; i < l->count; i++) result_free(l->items[i]);
    free(l->items); free(l);
}
```

- [ ] **Step 3: Write a failing test for the list plumbing**

Add `c-zxing/test_multi_main.c` that calls `multi_format_decode_multiple` on `benchmark/multi-qrcode-1`'s image and asserts `count >= 2`. Add a build rule mirroring an existing `test_*_main` target in the Makefile. Run it — expect FAIL (function returns 1 result until Task 3).

- [ ] **Step 4: Commit the plumbing**
```bash
git add c-zxing/zxing.h c-zxing/multi_format_reader.c c-zxing/test_multi_main.c c-zxing/Makefile
git commit -m "feat(zxing): DecodeResultList type + multi-decode entry point (plumbing)"
```

---

### Task 3: Port GenericMultipleBarcodeReader + QRCodeMultiReader

Translate the recursive tiling reader: decode once, then mask out the found barcode's bounding region and recurse on the sub-rectangles, deduping by `(format, text)`.

**Files:**
- Create: `c-zxing/multi/multi_barcode_reader.c`, `c-zxing/multi/multi.h`
- Modify: `c-zxing/multi_format_reader.c` (implement `multi_format_decode_multiple` to call it), `CMakeLists.txt`, `Makefile`

- [ ] **Step 1: Port `doDecodeMultiple`** — the algorithm decodes the whole bitmap; on success it records the result + its `ResultPoint` bounding box, then recurses into the up-to-4 regions outside that box (with the `MIN_DIMENSION_TO_RECUR` guard and the x/y offset translation). Because c-zxing does not track real ResultPoints (`multi_format_reader.c:78-93`), this port MUST add real corner tracking for multi images: have the underlying decoders populate `result_points` with true corners (QR/DataMatrix/Aztec already compute them internally — surface them instead of the current `{0,0}` placeholders). Without real corners, recursion can't subdivide.

- [ ] **Step 2: Port `QRCodeMultiReader`** — uses `MultiDetector.detectMulti` to find multiple QR finder-pattern groups in one pass, then decodes each. For the benchmark's `multi-qrcode-1`, this is the path Java uses.

- [ ] **Step 3: Implement `multi_format_decode_multiple`** in `multi_format_reader.c`: run the QR multi-detector first (for the QR-multi case), else the generic recursive reader; collect into a `DecodeResultList`; dedupe identical `(format,text)`.

- [ ] **Step 4: Build + pass the Task 2 test**

Run: `make -C benchmarks/c-zxing && make -C benchmarks/c-zxing <test_multi target>`
Expected: `count >= 2` for `multi-qrcode-1`. PASS.

- [ ] **Step 5: Commit**
```bash
git add c-zxing/multi/ c-zxing/multi_format_reader.c c-zxing/CMakeLists.txt c-zxing/Makefile
git commit -m "feat(zxing): port GenericMultipleBarcodeReader + QRCodeMultiReader"
```

---

### Task 4: Emit multiple TSV rows per image and wire multi into the run paths

The oracle compares result *sets*; C's emit path (`zxing.c:245-275`) writes exactly one row per image. Make it emit one row per decoded result, sorted by `(format, text)` to match the oracle's stable form.

**Files:** Modify `c-zxing/zxing.c` (the `--emit-oracle-tsv` loop and the normal `decode_worker` count path)

- [ ] **Step 1: Decide where multi runs**

Java's DaCapo harness uses `GenericMultipleBarcodeReader` for *every* image (per the spec's oracle-generation note). So C must call `multi_format_decode_multiple` on every image too — the success *count* for the summary line counts an image as decoded if it yields ≥1 result (matching Java's "decoded N files"). Verify this against the oracle: the summary counts files, not barcodes.

- [ ] **Step 2: Update the emit-oracle loop** in `zxing.c` to use the list and emit sorted rows:
```c
DecodeResultList *rl = src ? multi_format_decode_multiple(src, &hints) : NULL;
if (src) image_free(src);
const char *rel = relativize(path, data_root);
if (rl && rl->count > 0) {
    atomic_fetch_add(&success_count, 1);   /* one file decoded, regardless of N codes */
    /* sort rl->items by (format_name, text) for stable output */
    qsort(rl->items, rl->count, sizeof(DecodeResult*), cmp_result_fmt_text);
    for (int k = 0; k < rl->count; k++) {
        DecodeResult *r = rl->items[k];
        fputs(rel, tsv); fputs("\tdecoded\t", tsv);
        fputs(format_name(r->format), tsv); fputc('\t', tsv);
        write_escaped(tsv, r->text); fputc('\n', tsv);
    }
} else {
    fputs(rel, tsv); fputs("\tnot_found\t\t\n", tsv);
}
decode_result_list_free(rl);
```
Add the comparator near the top of `zxing.c`:
```c
static int cmp_result_fmt_text(const void *a, const void *b) {
    const DecodeResult *ra = *(const DecodeResult * const *)a;
    const DecodeResult *rb = *(const DecodeResult * const *)b;
    int c = strcmp(format_name(ra->format), format_name(rb->format));
    return c ? c : strcmp(ra->text, rb->text);
}
```

- [ ] **Step 3: Update `decode_worker`** (`zxing.c:76-111`) to also use `multi_format_decode_multiple`, counting an image as one success if `count>0`, so the digest-mode summary count matches Java.

- [ ] **Step 4: Run the focused multi gate**

Run: `bash benchmarks/c-zxing/tools/diff_subset.sh benchmarks/c-zxing/tools/multi_subset.txt`
Expected: `TOTAL 0`.

- [ ] **Step 5: Commit**
```bash
git add c-zxing/zxing.c
git commit -m "feat(zxing): emit per-result TSV rows; multi-barcode images match oracle"
```

---

### Task 5: Verify small-size known mismatch closes + no regression

- [ ] **Step 1:** Run `make -C benchmarks/c-zxing test-fidelity 2>&1 | tail -10`.
Expected: **small per-image mismatches now 0** (the `android-1/fail-2.jpg` UPC_A+UPC_E case closes); small digest still `04f4a7b...`; default MISSING/under-count down by the multi-image count; no new FALSE_POSITIVE.

- [ ] **Step 2:** Confirm the summary *count* didn't shift incorrectly. Because the summary counts files (not barcodes), switching every image to the multi path must not change single-barcode images' decoded/not-found status. Run the full default diff and confirm only the multi-row paths changed.

- [ ] **Step 3:** Update `FIDELITY.md` (small now 0 mismatches) and append `## Phase 5 (Multi)` to the baseline report. Commit:
```bash
git add c-zxing/FIDELITY.md c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 5 exit — multi-barcode; small mismatches now 0"
```

---

## Phase 5 Exit Criteria

- `diff_subset.sh multi_subset.txt` → `TOTAL 0`.
- Small per-image mismatches == 0; small digest unchanged.
- No new FALSE_POSITIVE; single-barcode outcomes unchanged.
