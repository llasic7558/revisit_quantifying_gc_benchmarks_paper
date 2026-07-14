---
name: c-zxing default-size parity with DaCapo
date: 2026-04-16
revised: 2026-06-17
status: design (revised — approved for planning)
---

# c-zxing: default-size parity with DaCapo

## Revision 2026-06-17 (authoritative deltas)

This spec was written 2026-04-16. Only Phase 0 (validation infra) and part of
Phase 1 (output/determinism) were ever implemented; the decoders `decode_aztec.c`,
`decode_maxicode.c`, and the stacked branch of `decode_rss.c` are still stubs
returning NULL, and no multi-barcode reader exists. The current state at
`-s default` is **634 per-image mismatches** (482 missing decode, 55 false
positive, 19 wrong format, 78 wrong text) — see
`c-zxing/golden/baseline-report-phase0.md`. `-s small` is clean (1 known
multi-barcode mismatch).

The following deltas were decided in the 2026-06-17 brainstorming session and
take precedence over the original text where they conflict:

- **D1 — Target reaffirmed: full default parity.** Gates A/B/C below are
  unchanged. 0 per-image mismatches at `-s default`, both DaCapo digests pass,
  `-s small` stays green.

- **D2 — Port-reference policy.** ZXing **Java 3.5.2** (the bundled
  `javase-3.5.2-jar-with-dependencies.jar`) is the sole *behavioral* oracle.
  The mature **zxing-cpp** library may be consulted as a *structural guide* for
  geometrically hard code only (Aztec bullseye detection, MaxiCode hex→square
  grid, binarizer block math). A decoder is "done" only when it passes
  `validate_per_image.py` against the **Java-3.5.2 oracle** — producing a
  *valid* decode is insufficient; it must produce the *same* decode, including
  the same failures Java has on hard images. Where zxing-cpp and Java 3.5.2
  diverge on any benchmark image, **Java 3.5.2 wins**.

- **D3 — Binarizer gate moved to the front (was Phase 6b).** HybridBinarizer
  byte-fidelity against Java is now **Phase 1b**, gating all decoder work
  (Phases 2–5). Rationale: a binarizer divergence silently corrupts every
  decoder built on top of it; verifying the foundation last means discovering
  foundational bugs last. If the binarizer is already faithful this is a cheap
  confirmation; if not, it is fixed before any decoder is ported. Phase 6's
  detection-robustness work no longer includes binarizer fidelity (moved out).

- **D4 — Scope boundary for sibling ports.** This effort touches **only**
  `c-zxing`. The other C ports need labeling, not deep porting:
  `c-luindex` and `c-graphchi` are left as anchors; `c-xalan`, `c-h2`,
  `c-lusearch`, `c-sunflow`, `c-biojava` need honest `FIDELITY.md` scope
  statements (faithful vs reduced-kernel) tracked separately in
  `TODO_BENCHMARK_VALIDITY.md`, not in this plan set.

The phase decomposition in Section 5 is updated accordingly (Phase 1b added;
Phase 6b removed).

## Purpose

Bring the `c-zxing` benchmark to full parity with the DaCapo Java `zxing` benchmark at `-s default` so that C vs Java performance comparison at default size is methodologically sound. Today c-zxing is restricted to `-s small` (22 images, 18/22 decoded) because at `-s default` (1254 images) it decodes only 564/1254 vs Java's 963/1254 — a 399-image gap driven by missing decoders and weak detection.

Acceptance is defined in three gates (Section 1: A, B, C). All three must pass.

Sibling spec to follow (not covered here): c-pmd default-size parity.

---

## Section 1 — Acceptance criteria

The c-zxing port is "complete" when, on the DaCapo `-s default` corpus (1254 images under `dacapo-23.11-MR2-chopin/dat/zxing/`):

### Gate A — DaCapo digest

- The C binary emits stdout whose DaCapo text-digest equals `4d8f1787b6f99db19a391449fe5284ffc7a75541`.
- Equivalent to: C emits exactly `\nDecoded 963 files out of 1254 successfully (76%)\n\n` (LF line endings, trailing blank line, ASCII `%` literal).
- Also required at `-s small`: digest `04f4a7b47096581eb50cee952eef21eacf609a22` (18/22 decodes).

### Gate B — Per-image equivalence

- For each of the 1254 images, C's outcome must equal Java's outcome. An outcome is a tuple `(status, format, text)`:
  - `status ∈ {decoded, not_found}`
  - `format ∈ {QR_CODE, DATA_MATRIX, AZTEC, MAXICODE, CODE_128, …}` (ZXing `BarcodeFormat` strings) when `status=decoded`; empty otherwise
  - `text` is the UTF-8 decoded string when `status=decoded`; empty otherwise
- Java's per-image outcomes are captured once via a dedicated reference run (Section 4) and frozen as the oracle.
- For multi-barcode images, the outcome is the set of result tuples from `GenericMultipleBarcodeReader` on both sides, serialized in a stable form: TSV rows sorted lexicographically by `(format, text)`. The oracle represents a multi-result image as N consecutive rows sharing the same `path`, one per decoded tuple, sorted by `(format, text)`.

### Gate C — Non-regression on existing small-size fidelity claims

- `-s small` continues to pass the existing small-size equivalence tests in `test_zxing_equivalence.py`.
- Byte-identical `--dump-results` `.txt` output across repeated single-threaded runs.

### Non-goals

- Matching Java's allocation count exactly. Allocation pattern is *comparable* (same order of magnitude, same distribution shape), not identical.
- Matching Java's wall-clock. The benchmark is a measurement target, not a performance target.
- Matching per-image *timing*. Only per-image *outcome*.
- Reproducing Java's internal intermediate state (e.g., binarized bit matrix byte-equality) — only final outcome matters.

---

## Section 2 — Scope inventory

What has to be built or hardened to close the 399-image gap (Java 963 → C 564) and pass Gate B. Numbers are images in the `-s default` corpus.

### 2.1 Missing decoders (full stubs today)

| Component | Java class | Images | Current state |
|---|---|---|---|
| Aztec detector + decoder | `com.google.zxing.aztec.{detector.Detector, decoder.Decoder}` | 37 (aztec-1: 15, aztec-2: 22) | `decode_aztec.c` is a 20-line stub returning NULL |
| MaxiCode reader + decoder | `com.google.zxing.maxicode.{MaxiCodeReader, decoder.*}` | 8 (maxicode-1) | `decode_maxicode.c` is a 17-line stub returning NULL |

### 2.2 Partial decoders (need completion)

| Component | Java class | Images | Gap |
|---|---|---|---|
| RSS Expanded Stacked | `com.google.zxing.oned.rss.expanded.RSSExpandedReader` (stacked branch) | 71 (rssexpandedstacked-1: 64, -2: 7) | `decode_rss.c` has RSS Expanded but not the row-combining stacked logic |
| Multi-barcode reader | `com.google.zxing.multi.{GenericMultipleBarcodeReader, qrcode.QRCodeMultiReader}` | 2 (multi-1, multi-qrcode-1) | No multi-reader exists; `multi_format_reader.c` is single-result |

### 2.3 Detection robustness (spread across all formats)

Estimated ≥280 images across `partial/` (60), `falsepositives/` + `falsepositives-2/` (47 — must *reject*), `inverted/` (1), and edge-case sub-directories of `upca-*/upce-*/ean-*/code*/qrcode-*/rss14-*/rssexpanded-*/itf-*/codabar-*/pdf417-*/datamatrix-*`:

- **`TRY_HARDER` semantics match** — Java's `MultiFormatReader` with `TRY_HARDER` does: try normal, then rotated 180° for 1D, then reflected. C's `multi_format_reader.c` must match that pass ordering.
- **Rotation/inversion** — 1D detectors must try multiple angles; `GlobalHistogramBinarizer` fallback pass for inverted images.
- **HybridBinarizer fidelity** — verify bit matrix matches Java's byte-for-byte for a reference image set. Any divergence cascades into all downstream decoders.
- **Per-decoder edge cases** — each existing decoder needs audit against its blackbox-N directory (e.g., `qrcode-4/5/6` are progressively harder than `qrcode-1`).
- **Falsepositive rejection** — the 47 images in `falsepositives*/` are images Java correctly declines to decode. C's detectors may currently *accept* some of these (false positives inflate decode count and break Gate B).

### 2.4 Output & harness layer

| Item | Current | Required |
|---|---|---|
| Summary line format | `"\nDecoded %d files out of %d successfully (%d%%)\n"` | Same + *trailing blank line* — verify exact byte match (Java's `println` on a string ending in `\n` produces `\n\n`) |
| File iteration order | `qsort(strcmp)` on collected paths | Must match Java's `Files.walk().sorted()` (same UTF-8 lexicographic order — should already match; verify) |
| File type filter | `.jpg/.jpeg/.png/.gif/.bmp` | Same (verify `.gif` actually loads via stb_image — may need to skip non-first-frame GIFs) |
| Scaled threading | Hard-coded `-t 1` default, user opts in | C stays single-threaded (Section 4.1) |

### 2.5 Validation infrastructure (new)

- `tools/gen_java_oracle.java` — runs ZXing directly on each image, writes TSV `path<TAB>status<TAB>format<TAB>text`. Multi-barcode images emit multiple rows sharing `path`, sorted by `(format, text)`. Oracle generated once, committed to `c-zxing/golden/{small,default}-oracle.tsv`.
- `tools/validate_per_image.py` — runs C binary in an instrumented mode that emits the same TSV, diffs against oracle, categorizes mismatches (missing decode, wrong format, wrong text, false positive).
- `tools/verify_digest.sh` — runs C binary, pipes stdout through DaCapo's `FileDigest` tool, compares.
- CI hook: `make test-fidelity` runs all three at small and default sizes.

### 2.6 Known gotchas / required audits

- **`.gif` loading** — stb_image *can* decode GIFs but only the first frame; verify matches Java's `ImageIO.read()` single-frame behavior.
- **Charset pinning** — Java ZXing's `Result.text` encoding for byte-mode QR is platform-default charset → the reference run must pin `-Dfile.encoding=UTF-8` so the oracle is stable.
- **Oracle thread-count independence** — DaCapo at `-s default` uses `per_cpu` scaled threading — Java's per-image decode results are thread-count-independent (work-stealing queue), but we must verify this empirically by running the oracle twice at different thread counts.

---

## Section 3 — Architecture & components

Following existing c-zxing patterns (one `.c` file per decoder family, shared `bit_matrix`/`binarizer`/`reed_solomon`, single-entry `decode_*()` functions returning `DecodeResult*`).

### 3.1 New source files

```
c-zxing/
├── aztec/                          (new subdirectory for Aztec family)
│   ├── aztec_detector.c            ports com.google.zxing.aztec.detector.Detector
│   ├── aztec_decoder.c             ports com.google.zxing.aztec.decoder.Decoder
│   ├── aztec_bit_matrix_parser.c   extracts data codewords from oriented matrix
│   └── aztec.h                     (internal header, not exposed to zxing.h)
├── maxicode/
│   ├── maxicode_reader.c           ports MaxiCodeReader (hexagonal → square BitMatrix)
│   ├── maxicode_decoder.c          ports decoder.Decoder
│   ├── maxicode_bit_matrix_parser.c
│   └── maxicode.h
├── multi/
│   ├── multi_barcode_reader.c      ports GenericMultipleBarcodeReader
│   └── multi_qrcode_reader.c       ports QRCodeMultiReader subclass
├── rss_expanded_stacked.c          row-combining logic for stacked RSS Expanded
└── tools/
    ├── gen_java_oracle.java        Java reference runner (produces golden TSV)
    ├── validate_per_image.py       diff C outcomes vs oracle
    └── verify_digest.sh            DaCapo digest check
```

### 3.2 Modified existing files

| File | Change |
|---|---|
| `decode_aztec.c` | Delete stub; becomes thin dispatcher into `aztec/` module, preserving the `DecodeResult *decode_aztec(...)` entry point |
| `decode_maxicode.c` | Same pattern — becomes dispatcher into `maxicode/` module |
| `decode_rss.c` | Extend `decode_rss_expanded()` to detect and combine stacked rows via `rss_expanded_stacked.c` |
| `multi_format_reader.c` | (a) Match Java's `TRY_HARDER` pass ordering exactly; (b) call multi-reader path when image indicates multi-barcode; (c) correct 1D/2D reader ordering per hint |
| `binarizer.c` | Audit `HybridBinarizer` against Java reference; add any fidelity fixes needed |
| `detector_1d.c` | Add rotation-retry passes (0°, 180°, transposed for 1D-vertical) to match Java's 1D `OneDReader.doDecode()` loop |
| `zxing.c` | (a) Verify summary-line emission is byte-exact; (b) add `--emit-oracle-tsv <path>` mode for validation harness; (c) preserve single-threaded default for determinism |
| `CMakeLists.txt` / `Makefile` | Build new subdirectories; add `zxing_validate_fidelity` test target |
| `FIDELITY.md` | Update status to "INCLUDED (small + default)" once gates pass |

### 3.3 Interface contract per decoder module

Each `X_detector.c` + `X_decoder.c` pair exposes exactly one C function for integration:

```c
/* aztec/aztec.h */
DecodeResult *aztec_decode(const LuminanceSource *src, const DecodeHints *hints);
```

Internally, modules are free to add helper types in the private header, but they must not expose them via `zxing.h`. This keeps the public API surface unchanged.

### 3.4 MultiFormatReader control flow (the critical path)

C must match Java's `MultiFormatReader.decodeInternal()` exactly. Pseudocode:

```
if !try_harder:
  # Fast path: single attempt on normal image
  for format in requested_formats_in_canonical_order:
    try decoder(bitmap)
  return NOT_FOUND
else:
  # try_harder: multi-pass
  pass 1: normal bitmap, 1D readers then 2D readers (if both enabled)
  pass 2: 2D readers only (1D already tried in pass 1's harder mode)
  pass 3: rotated 180° for 1D formats
```

The canonical format order in Java is:
UPC_A → UPC_E → EAN_13 → EAN_8 → RSS_14 → RSS_EXPANDED → CODE_39 → CODE_93 → CODE_128 → ITF → CODABAR → QR_CODE → DATA_MATRIX → AZTEC → PDF_417 → MAXICODE.

Any deviation in C shifts per-image decisions on ambiguous images (e.g., a blurry image readable as either CODE_128 or ITF).

### 3.5 Data flow through the pipeline

```
image file
  → image_loader.c (stb_image)                [unchanged]
  → LuminanceSource                           [unchanged struct]
  → HybridBinarizer → BitMatrix               [audit for fidelity]
  → MultiFormatReader                         [control flow must match Java]
      ├── 1D path: detector_1d → decode_{code128,ean,…}
      ├── 2D path: decode_{qr,datamatrix,pdf417,aztec,maxicode}
      └── multi path: multi_barcode_reader    [new — for multi-1, multi-qrcode-1]
  → DecodeResult{status,format,text}          [unchanged]
  → summary counter
```

### 3.6 Oracle generation & validation harness

```
gen_java_oracle.java  (run once per corpus size)
    Input: <corpus-dir>
    Output: golden/<size>-oracle.tsv with columns: path | status | format | text
    Encoding: UTF-8 locked (-Dfile.encoding=UTF-8 -Duser.language=en -Duser.country=US)

c-zxing --emit-oracle-tsv <path> <corpus>   (new C mode)
    Same output format; called by validation harness

validate_per_image.py
    Reads golden/<size>-oracle.tsv (Java) + c_run.tsv (C)
    Emits: per-image diff, category rollup (false positives, missing decodes,
           wrong format, wrong text, encoding mismatches)
    Exit 0 only if zero mismatches.

verify_digest.sh
    Runs: c-zxing -s <size> > stdout.log
    Runs: java -cp dacapo.jar org.dacapo.harness.FileDigest -t stdout.log
    Compares digest to expected
```

---

## Section 4 — Threading, determinism, and output contract

### 4.1 Threading model decision: single-threaded for C

C stays single-threaded (`-t 1` default). Rationale:

1. Consistent with all other c-benchmarks in this repo (~0.95 CPU utilization per scorecard).
2. Removes the "thread-unsafe counters" TODO as a blocker — no retrofit needed.
3. Guarantees deterministic per-image and aggregate output required by Gates A & B.

Java's DaCapo run with `per_cpu` threading is the *reference*, not the *parity target*. The scorecard already documents this as an intentional language-ecosystem difference — same policy applies here. The measurement scorecard will report both sides' actual thread utilization (already captured via `perf stat task-clock`).

### 4.2 Deterministic work assignment (already correct)

Current `zxing.c` already has the right foundation: files collected into `FileList`, then `qsort(strcmp)` before iteration. Work order is deterministic and reproducible across runs. Keep as-is.

### 4.3 Oracle determinism (Java side)

The Java reference must produce byte-identical oracle output across runs. Requires:

- Run `gen_java_oracle.java` single-threaded (don't use `MultiFormatReader` inside an `ExecutorService`).
- Pin locale: `-Dfile.encoding=UTF-8 -Duser.language=en -Duser.country=US`.
- Empirical test: run oracle generation 3× at different thread counts (1, 2, nproc), confirm byte-identical TSVs before freezing the oracle.
- If any thread-count variance is detected, fall back to single-threaded oracle + document as a known Java-side non-determinism.

### 4.4 DaCapo output contract (Gate A literal bytes)

The exact stdout C must produce at `-s default`:

```
<LF>Decoded 963 files out of 1254 successfully (76%)<LF><LF>
```

Where `<LF>` is byte `0x0A`. Total: 48 bytes. Verified against actual DaCapo run; `FileDigest -t` confirms `0x4d8f1787...`.

Implementation rule in `zxing.c`:

- When `size=small|default` **and** `iterations==1`: emit exactly `printf("\nDecoded %d files out of %d successfully (%d%%)\n\n", …)`.
- When `iterations>1` or `size==NULL`: keep current output (with `iteration N: Xs` lines) for dev ergonomics; this path isn't digest-validated.
- Percent integer: `total > 0 ? (decoded * 100 / total) : 0` — Java uses integer truncation (not rounding). Verified: `963*100/1254 = 76`. Match exactly.
- No other stdout writes when `size` is set and `iterations==1` (no "Iteration N/N:" lines, no duplicate summaries).

### 4.5 Iteration semantics

Java DaCapo runs 1 iteration by default; the digest is computed on the stdout of the final (only) iteration. C binary's default is also `-n 1`. Align:

- `-s small -n 1` and `-s default -n 1` must both pass Gate A.
- Multi-iteration mode (`-n N` with `N>1`) is a dev/perf aid and explicitly not subject to Gate A.

### 4.6 Side-effect determinism

- `--dump-results` currently writes `.txt` files next to each image. Under single-threaded mode, the write order is deterministic. When running validation in a shared source dir, this pollutes the tree — validation harness must use `--scratch-dir` (new flag) that copies images into a scratch location for dump-result tests, or the tests must run with `--dump-results` disabled. Default: disabled.
- `stderr`: must remain empty at `-s small` and `-s default` to match Java's stderr digest `0xda39a3ee5e6b4b0d3255bfef95601890afd80709` (SHA-1 of empty string). Any stb_image warnings or debug prints must go to a separate log file, not stderr. Audit current code for stray `fprintf(stderr, …)`.

### 4.7 Validation pass criteria (combined gates)

The fidelity build is "green" only when all four pass:

| Check | Command | Expected |
|---|---|---|
| Small digest | `verify_digest.sh -s small` | `04f4a7b47096581eb50cee952eef21eacf609a22` |
| Default digest | `verify_digest.sh -s default` | `4d8f1787b6f99db19a391449fe5284ffc7a75541` |
| Small per-image | `validate_per_image.py small` | 0 mismatches vs oracle |
| Default per-image | `validate_per_image.py default` | 0 mismatches vs oracle |

---

## Section 5 — Phase decomposition (sub-plan map)

Each phase becomes its own implementation plan (via `writing-plans`) after this spec is approved. Phases 2–5 are parallelizable; 0 and 1 gate everything; 6 runs after 2–5 so residual mismatches are correctly attributable.

### Phase 0 — Validation infrastructure & baseline (gates everything)

- Build `tools/gen_java_oracle.java` with UTF-8 locale pinning.
- Produce frozen `golden/small-oracle.tsv` and `golden/default-oracle.tsv`, commit under git.
- Build `tools/validate_per_image.py` (reads both TSVs, categorizes diffs).
- Build `tools/verify_digest.sh`.
- Add `--emit-oracle-tsv <path>` mode to `zxing.c`.
- Run baseline: measure current C mismatch count per category (missing-decode / wrong-format / wrong-text / false-positive) — establishes the "before" number for every later phase.
- Integrate: `make test-fidelity` target, CI hook.
- **Exit criteria**: baseline numbers recorded in spec, harness produces reproducible output on 3 re-runs.

### Phase 1 — Output & determinism hardening (unlocks Gate A pre-parity)

- Lock summary-line byte format; verify against actual `FileDigest` output.
- Audit all `fprintf(stderr, …)` in c-zxing — any stray writes moved to a logfile or removed.
- Audit file-traversal order against Java's `Files.walk().sorted()` (UTF-8 lexicographic) — fix if mismatched.
- Audit `.gif` loading (stb_image vs Java `ImageIO.read`).
- **Exit criteria**: stderr digest matches `0xda39a3ee5e6b4b0d3255bfef95601890afd80709` at both sizes. Stdout bytes are identical across 3 single-threaded runs. (Gate A digest still fails — expected; it will pass only after phases 2–6 close the decode-count gap.)

### Phase 1b — HybridBinarizer fidelity gate (D3 — gates all decoder work)

Moved ahead of decoder ports (was Phase 6b). The whole pipeline feeds off the
BitMatrix produced by `binarizer.c`; if it diverges from Java's
`HybridBinarizer`, every downstream decoder is built on sand.

- Emit reference BitMatrix dumps from Java `HybridBinarizer` on a curated
  subset (≥20 images spanning 1D/2D, light/dark, blurry/clean).
- Add a C dump mode and compare byte-for-byte.
- Fix any divergence in `binarizer.c` (block size, threshold math, min-dynamic
  -range fallback, edge handling).
- **Exit**: byte-identical BitMatrix on the curated subset; documented in
  `c-zxing/FIDELITY.md`. No decoder phase (2–5) starts until this passes.

### Phase 2 — Aztec decoder (+37 images toward Gate B)

- Port `com.google.zxing.aztec.detector.Detector` → `aztec/aztec_detector.c`.
- Port `com.google.zxing.aztec.decoder.Decoder` + `BitMatrixParser` → `aztec/aztec_decoder.c`, `aztec/aztec_bit_matrix_parser.c`.
- Wire into `multi_format_reader.c`'s 2D path (canonical position: after DATA_MATRIX, before PDF_417).
- Reed-Solomon: GF(2^4) for mode, GF(2^{6,8,10,12}) for data — reuse existing `reed_solomon.c` with extended field support.
- **Exit**: `aztec-1` (15) + `aztec-2` (22) per-image parity with Java oracle.

### Phase 3 — MaxiCode decoder (+8 images)

- Port `MaxiCodeReader` (hexagonal → 30×33 `BitMatrix`) → `maxicode/maxicode_reader.c`.
- Port `decoder.Decoder` + `BitMatrixParser` → `maxicode/maxicode_decoder.c`, `maxicode/maxicode_bit_matrix_parser.c`.
- Wire in after Aztec in canonical format order.
- **Exit**: `maxicode-1` (8) per-image parity.

### Phase 4 — RSS Expanded Stacked (+71 images)

- Port `RSSExpandedReader` stacked-row detection + combining → `rss_expanded_stacked.c`.
- Extend `decode_rss.c` to invoke stacked path when `RSSExpandedReader.decodeRow()` accumulates partial rows.
- **Exit**: `rssexpandedstacked-1` (64) + `rssexpandedstacked-2` (7) per-image parity.

### Phase 5 — Multi-barcode reader (+2 images)

- Port `GenericMultipleBarcodeReader` → `multi/multi_barcode_reader.c`.
- Port `QRCodeMultiReader` subclass → `multi/multi_qrcode_reader.c`.
- Extend C's result-emission path to write multiple TSV rows for multi-barcode images (format already defined by Phase 0; the Phase-0 oracle already contains multi-row entries for `multi-1` and `multi-qrcode-1`, since `gen_java_oracle.java` uses Java's `GenericMultipleBarcodeReader` for all images).
- **Exit**: `multi-1` (1) + `multi-qrcode-1` (1) per-image parity.

### Phase 6 — Detection robustness hardening (+remaining ~280 images)

Runs last. After Phases 2–5, residual mismatches are attributable to detection, not missing decoders. Sub-milestones (each independently measurable):

- **6a — `TRY_HARDER` pass ordering audit**: compare `multi_format_reader.c` against Java's `MultiFormatReader.decodeInternal`. Fix 1D-then-2D ordering, rotation retries.
- **6b — (moved to Phase 1b)**: HybridBinarizer fidelity now gates decoder work; see Phase 1b.
- **6c — 1D rotation/transpose retries**: `detector_1d.c` must match `OneDReader.doDecode` retry loop.
- **6d — Falsepositive rejection audit**: run C on `falsepositives*/` (47 images), confirm all reject. Tighten any decoder that accepts noise.
- **6e — Per-decoder blackbox audits**: for each format X, compare C vs oracle on `blackbox/X-*/`. For each mismatch, trace root cause (decoder bug vs detection vs binarizer). Fix in order of impact.
- **Exit**: 0 mismatches vs oracle at `-s default`; Gate A digest passes.

### Phase 7 — Gate verification, docs, scorecard (final)

- Run all gates: small digest, default digest, small per-image, default per-image — all pass.
- Update `c-zxing/FIDELITY.md` status → INCLUDED (small + default).
- Update `docs/benchmark-fidelity-scorecard.md` zxing row: status → YES (small + default), remove "SMALL ONLY" caveat.
- Update `perf_harness/benchmarks.yaml` to enable `default` size for zxing.
- Measure and record: C last_iter time, C RSS at `-s default` on the AWS bare-metal hosts (Graviton + c6g).
- Run the full harness sweep; produce the updated comparison row for the scorecard's "Validated Default-Size Results" table.

### Sub-plan table for implementation

| # | Plan file | Prereq | Expected ΔC decodes |
|---|---|---|---|
| 0 | (done) `docs/superpowers/plans/2026-04-16-c-zxing-default-phase0-validation.md` | none | — |
| 1 | `…-phase1-output-determinism.md` | 0 | — |
| 1b | `…-phase1b-binarizer-fidelity.md` | 1 | — (gates 2–5) |
| 2 | `…-phase2-aztec.md` | 1b | +37 |
| 3 | `…-phase3-maxicode.md` | 1b | +8 |
| 4 | `…-phase4-rss-stacked.md` | 1b | +71 |
| 5 | `…-phase5-multi.md` | 1b | +2 |
| 6 | `…-phase6-detection-hardening.md` | 2, 3, 4, 5 | +≈280 |
| 7 | `…-phase7-gates-scorecard.md` | 6 | — |

Per the 2026-06-17 decision, all remaining plans (Phase 1 → 7) are written up
front. Phase 0 is already implemented.

### Risks

- **Aztec / MaxiCode scope risk**: Each is ~2000–3000 LOC of Java. Direct port ratio to C is typically 1.3–1.5×. Aztec especially uses complex geometric constructions (bullseye detection, matrix orientation) that are error-prone to translate. Plausible outcome: Phase 2 or 3 takes 2–3× longer than Phases 4 & 5.
- **Phase 6 scope uncertainty**: The ~280-image detection gap is arithmetic (`399 − 37 − 8 − 71 − 2 − 1`) *assuming* no cross-contamination. In reality, some of those 280 are images Java decodes only because its Aztec/MaxiCode decoder succeeded on an ambiguous detection path — once Phase 2/3 are in, the residual may be smaller or differently distributed. Baseline re-measurement at the start of Phase 6 is required.
- **HybridBinarizer divergence**: If Phase 6b finds C's binarizer differs from Java's on any image in the blackbox corpus, that failure cascades through every downstream decoder. Could force a rewrite of `binarizer.c` mid-project.
- **Workload-stats comparability**: Gates B/C cover *outcomes*, not *work profile*. It's possible to pass all gates while C's allocation pattern diverges significantly from Java's (e.g., different scratch data structures). Spot-check `--alloc-stats` after Phases 2/3 to confirm order-of-magnitude sensibility.

---

## References

- DaCapo Zxing harness bytecode (extracted from `dacapo-23.11-MR2-chopin.jar`): `org.dacapo.harness.Zxing` calls `com.google.zxing.client.j2se.CommandLineRunner.main(["--recursive", "--brief", "--try_harder", <input>])`.
- DaCapo `-s default` expected digest: `0x4d8f1787b6f99db19a391449fe5284ffc7a75541` (SHA-1 via `org.dacapo.harness.FileDigest -t`).
- DaCapo `-s small` expected digest: `0x04f4a7b47096581eb50cee952eef21eacf609a22`.
- Expected stderr digest (empty): `0xda39a3ee5e6b4b0d3255bfef95601890afd80709`.
- Upstream ZXing Java source (version `3.5.2`): bundled as `dacapo-23.11-MR2-chopin/jar/zxing/javase-3.5.2-jar-with-dependencies.jar` (core classes from `com.google.zxing.*`).
- Existing c-zxing fidelity doc: `benchmarks/c-zxing/FIDELITY.md`.
- Existing scorecard: `benchmarks/docs/benchmark-fidelity-scorecard.md`.
- Related TODO: `benchmarks/TODO_FIDELITY_AND_VALIDATION.md` § `c-zxing`.
