# c-zxing Phase 4: RSS Expanded Stacked Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Complete `decode_rss.c`'s RSS Expanded path with the stacked-row detection + combining logic so the 71 stacked images (`blackbox/rssexpandedstacked-1`, `-2`) match the Java oracle.

**Architecture:** Translation task. Truth = ZXing **Java 3.5.2** `com.google.zxing.oned.rss.expanded.RSSExpandedReader` (the stacked branch: `RowsExpandedReader`/pair-row accumulation). zxing-cpp's RSS is a permitted structural guide for the row-pairing geometry only (D2). Verification = the per-image stacked oracle subset. **Read the existing `decode_rss.c` first** — the stubs there (`decode_rss_expanded_row`) show the current entry shape; the linear (non-stacked) RSS Expanded path may also be incomplete and is in scope only insofar as the oracle requires it.

**Tech Stack:** C11, `detector_1d.c` (row iteration / `BitArray`), Phase 0 oracle harness, `diff_subset.sh`.

Spec: §2.2, §5 Phase 4. Prereq: Phase 1b green.

**Java source to read first:**
- `com.google.zxing.oned.rss.expanded.RSSExpandedReader` (`decodeRow`, `reset`, the `rows` accumulator, `checkRows`, `isValidSequence`, `storeRow`)
- `com.google.zxing.oned.rss.expanded.ExpandedRow`, `ExpandedPair`, `decoders.AbstractExpandedDecoder` (high-level GS1 decode)
- `com.google.zxing.oned.rss.{Pair, DataCharacter, RSSUtils, AbstractRSSReader}`

---

### Task 1: Stacked oracle subset + failing baseline

**Files:** Create `c-zxing/tools/rss_stacked_subset.txt`

- [ ] **Step 1:** Create the subset:
```
blackbox/rssexpandedstacked-1
blackbox/rssexpandedstacked-2
```

- [ ] **Step 2:** Run baseline:
```bash
cd benchmarks/c-zxing && make
bash tools/diff_subset.sh tools/rss_stacked_subset.txt
```
Expected: ~71 `MISSING_DECODE`, `TOTAL 71`. (If some already decode, record the real number — that's the target to reach 0.)

- [ ] **Step 3:** Commit:
```bash
git add c-zxing/tools/rss_stacked_subset.txt
git commit -m "test(zxing): RSS Expanded Stacked oracle subset"
```

---

### Task 2: Audit the current RSS Expanded implementation

`decode_rss.c` is small (`decode_rss_expanded_row` is a stub returning NULL per the file header), so the *linear* RSS Expanded path likely also returns nothing. Determine how much of the non-stacked path exists, since stacked builds on it.

**Files:** Inspect `c-zxing/decode_rss.c`, `c-zxing/detector_1d.c`

- [ ] **Step 1:** Run:
```bash
grep -n "rss\|RSS\|expanded\|decode_rss" benchmarks/c-zxing/decode_rss.c benchmarks/c-zxing/detector_1d.c
bash tools/diff_subset.sh <(echo blackbox/rssexpanded-1; echo blackbox/rssexpanded-2) 2>/dev/null || true
# Also check the non-stacked RSS Expanded dirs to see if the linear path works:
printf 'blackbox/rssexpanded-1\nblackbox/rssexpanded-2\n' > /tmp/rssexp.txt
bash tools/diff_subset.sh /tmp/rssexp.txt
```
Expected: reveals whether linear RSS Expanded already decodes. If linear RSS Expanded is also all-missing, the port must cover both `decodeRow` (linear) AND the stacked accumulator. Record the scope finding in the commit message of Task 3.

---

### Task 3: Port the linear RSS Expanded row decode (if absent)

Translate `RSSExpandedReader.decodeRow` → a working single-row pair finder + GS1 high-level decode, exposed as `decode_rss_expanded_row`.

**Files:** Modify `c-zxing/decode_rss.c`; possibly add `c-zxing/decode_rss_expanded.c` if the file grows unwieldy (>~600 lines).

- [ ] **Step 1: Port pair-finding** — `findNextPair`, `parseFoundFinderPattern`, `decodeDataCharacter`, the finder-pattern + weight tables (`FINDER_PATTERNS`, `WEIGHTS`, `SYMBOL_WIDEST`, etc. from `AbstractRSSReader`/`RSSExpandedReader`). Preserve the exact `getRSSvalue`/combinations math.

- [ ] **Step 2: Port high-level GS1 decode** — `AbstractExpandedDecoder.createDecoder` dispatch + the general-purpose decoder (`GeneralAppIdDecoder.decodeAllCodes`, FNC1 handling, the AI table). The decoded `text` (with FNC1 → group separators) must match the oracle byte-for-byte.

- [ ] **Step 3: Verify linear path against its subset**

Run: `bash benchmarks/c-zxing/tools/diff_subset.sh /tmp/rssexp.txt`
Expected: linear `rssexpanded-*` reaches `TOTAL 0` (or matches whatever Java decodes). Commit:
```bash
git add c-zxing/decode_rss.c c-zxing/decode_rss_expanded.c 2>/dev/null
git commit -m "feat(zxing): port linear RSS Expanded row decode"
```

---

### Task 4: Port the stacked row-combining logic

Translate the stacked branch of `RSSExpandedReader`: accumulate partial rows across image scan rows, pair even/odd rows, validate sequences, and combine into a full codeword set before high-level decode.

**Files:** Modify `c-zxing/decode_rss.c` / `decode_rss_expanded.c`

- [ ] **Step 1: Port the row accumulator** — the `rows` list (`ExpandedRow` with its `ExpandedPair`s + row number), `storeRow` (dedup + insertion), `isPartialRow`, `removePartialRows`, `checkRows` (recursive combination search), and `isValidSequence`. This is the heart of "stacked": a single image row yields partial pairs; the reader retries multiple rows and stitches a complete pair sequence.

- [ ] **Step 2: Wire stacked accumulation into the multi-row scan**

The driver must call the RSS Expanded reader across multiple rows and let it accumulate. Match how `multi_format_reader.c` / `detector_1d.c` iterate rows for 1D `try_harder`. Ensure the reader's accumulator persists across the row loop for one image and is `reset()` per image (mirror `RSSExpandedReader.reset()`).

- [ ] **Step 3: Run the stacked gate**

Run: `bash benchmarks/c-zxing/tools/diff_subset.sh benchmarks/c-zxing/tools/rss_stacked_subset.txt`
Expected: `TOTAL 0`. Debug per-image against single-image Java `RSSExpandedReader` for any residual.

- [ ] **Step 4: Commit**
```bash
git add c-zxing/decode_rss.c c-zxing/decode_rss_expanded.c 2>/dev/null
git commit -m "feat(zxing): RSS Expanded Stacked row combining; rssexpandedstacked-1/2 match oracle"
```

---

### Task 5: No-regression + record

- [ ] **Step 1:** Run `make -C benchmarks/c-zxing test-fidelity 2>&1 | tail -8`. Expected: MISSING_DECODE down by ~71; FALSE_POSITIVE not increased (RSS finder patterns can mis-trigger on dense 1D — verify `falsepositives*` and other 1D dirs did not regress).

- [ ] **Step 2:** Append counts to `golden/baseline-report-phase0.md` under `## Phase 4 (RSS Stacked)`. Commit:
```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 4 exit — RSS Expanded Stacked closes ~71 missing decodes"
```

---

## Phase 4 Exit Criteria

- `diff_subset.sh rss_stacked_subset.txt` → `TOTAL 0`.
- Linear `rssexpanded-*` not regressed; FALSE_POSITIVE not increased.
