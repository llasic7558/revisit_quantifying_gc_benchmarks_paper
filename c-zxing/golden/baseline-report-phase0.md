# c-zxing Phase 0 Baseline Report

**Date:** 2026-04-16
**Commit:** `62a383d` (pre-baseline; this report is appended as the next commit)
**Host:** Darwin 25.3.0 x86_64 (macOS)

Captured before any Phase 1–7 work begins. These numbers represent the
state of `c-zxing` against the frozen Java oracle at the start of the
default-parity project. Every later phase MUST reduce these numbers.

## -s small (22 images)

### Digest
| Expected | Computed | Match |
|---|---|---|
| `04f4a7b47096581eb50cee952eef21eacf609a22` | `04f4a7b47096581eb50cee952eef21eacf609a22` | **YES** |

C and Java both decode 18/22 images at `-s small`, so the summary line
(the only thing in DaCapo stdout under `--brief`) is byte-identical.
Gate A already passes at small.

### Per-image mismatches (vs small-oracle.tsv)
| Category | Count |
|---|---|
| Total mismatches | 1 |
| MISSING_DECODE   | 1 |
| FALSE_POSITIVE   | 0 |
| WRONG_FORMAT     | 0 |
| WRONG_TEXT       | 0 |

The one MISSING_DECODE is `benchmark/android-1/fail-2.jpg`: Java's
`GenericMultipleBarcodeReader` extracts both `UPC_A` and `UPC_E` from a
single image; C's `multi_format_decode` returns only the first (`UPC_A`).
Closes when Phase 5 ports `GenericMultipleBarcodeReader`.

## -s default (1254 images)

### Digest
| Expected | Computed | Match |
|---|---|---|
| `4d8f1787b6f99db19a391449fe5284ffc7a75541` | `c786128e4ea6fee9c6dd62989645e9c5610cc8f2` | **NO** |

### Per-image mismatches (vs default-oracle.tsv)
| Category | Count |
|---|---|
| Total mismatches | 634 |
| MISSING_DECODE   | 482 |
| FALSE_POSITIVE   | 55 |
| WRONG_FORMAT     | 19 |
| WRONG_TEXT       | 78 |

### Interpretation

- **MISSING_DECODE (482)** dominates, as expected: all 37 Aztec + 8 MaxiCode + 71 RSS Expanded Stacked + at least 1 multi-barcode subset are in here, plus ~365 detection-robustness gaps spread across all formats. Phases 2–6 attack this.
- **FALSE_POSITIVE (55)** is the second-largest bucket — C is incorrectly decoding 55 images that Java correctly rejects. Most likely sources: false triggers on `falsepositives*/` directories (47 images) or noise-accepting 1D detectors. Phase 6d explicitly targets this.
- **WRONG_FORMAT (19)** — C reports a different `BarcodeFormat` than Java on these images. Root cause is usually ambiguous detection (e.g., a blurry Code-128 detected as ITF, or UPC_A detected as EAN_13). Phase 6a (TRY_HARDER pass-order audit) and per-decoder audits should shrink this.
- **WRONG_TEXT (78)** — both C and Java decoded the same format but disagree on text. Two known sub-causes: (a) charset-detection gap in C — Java runs `StringUtils.guessCharset` for byte-mode QR, C emits raw bytes; (b) minor encoding edge cases in specific decoders. The Python parser reads the TSV with `errors="replace"`, so non-UTF-8 C bytes show up here as U+FFFD replacement mismatches. Phase 6 will need a charset-detection port for QR byte mode.

## Notes

- Oracle regenerated from `javase-3.5.2-jar-with-dependencies.jar` (DaCapo's bundled ZXing) with `TRY_HARDER=true` and all formats enabled, using `GenericMultipleBarcodeReader` for multi-barcode support.
- C binary built with default `Makefile` target (no allocator variants), at commit `62a383d` (merge of Tasks 1–10).
- Tools used: `tools/gen_java_oracle.java` (via `tools/regen_oracle.sh`), `tools/validate_per_image.py`, `tools/verify_digest.sh`.
- `validate_per_image.py` currently parses the C TSV with `errors="replace"` to avoid crashes on C-emitted non-UTF-8 bytes; the resulting U+FFFD mismatches are legitimate WRONG_TEXT entries that Phase 6's charset work must fix.

## Phase 1 findings

**Date:** 2026-06-17 — **Host:** Darwin 25.3.0 x86_64 (macOS)

Empirical capture of the byte format that produces the *passing* `-s small`
digest (`04f4a7b47096581eb50cee952eef21eacf609a22`), per Phase 1 Task 1.

`xxd` of `./zxing -s small` stdout, final bytes:

```
... 2028 3831 2529 0a        essfully (81%).
```

The output is exactly:

```
<LF>Decoded 18 files out of 22 successfully (81%)<LF>
```

i.e. **one leading LF and a single trailing LF** (final byte `0x0A`, not
`0x0A 0x0A`). The design spec §4.4 assumed a *double* trailing LF (`\n\n`);
that assumption is **wrong**. The summary line format that produces the
passing small digest is: `"\nDecoded %d files out of %d successfully (%d%%)\n"`
(single trailing `\n`). This observed pattern is the source of truth for
Phase 1 Task 2, overriding the spec.

`stderr` on the same run: 0 bytes (matches the empty-stderr gate
`da39a3ee5e6b4b0d3255bfef95601890afd80709`).

## Phase 1 exit (2026-06-17)

All Phase 1 exit criteria met on macOS:

- `-s small` stdout reproduces digest `04f4a7b47096581eb50cee952eef21eacf609a22`;
  stdout byte-identical across 3 single-threaded runs.
- `-s small` and `-s default` stderr both empty (0 bytes) across all runs —
  matches empty-stderr digest `da39a3ee5e6b4b0d3255bfef95601890afd80709`. The
  only `fprintf(stderr,...)`/`perror` sites are misuse-only (usage, unknown
  size, oracle-file open failure); none fire on a valid preset decode.
- C's enumerated image set equals Java's oracle path set exactly (1254 paths,
  same lexicographic order). No enumeration/`.gif` divergence.
- `-s default` stdout byte-identical across 3 runs.
- Per-image mismatches unchanged from baseline: small=1, default=634
  (482 MISSING_DECODE / 55 FALSE_POSITIVE / 19 WRONG_FORMAT / 78 WRONG_TEXT).
- `-s default` digest still FAILS (`c786128e…`) — expected; closes after
  Phases 2–6.

Summary emission was made explicit for preset + single-iteration runs
(`digest_mode` in `zxing.c`), using the single-trailing-LF format verified in
Task 1. Regression guard: `test_summary_bytes.sh`.

## Phase 1b exit (2026-06-17) — binarizer fidelity + rebased baseline

`make test-binarizer`: **19/20 byte-identical** to Java `HybridBinarizer`,
20/20 within gate (the lone JPEG within tolerance; see FIDELITY.md, decision A).

Two binarizer fixes landed (neighbor-weight swap + rounded-ITU luma /
transparent→white). Because the binarizer is now faithful, the old compensating
errors are gone and a few latent downstream decoder bugs are newly exposed. Per
approved **decision B**, the faithful binarizer is kept and the default per-image
baseline is **rebased 634 → 636**:

| Category | Phase-0 baseline | After Phase 1b | Δ |
|---|---:|---:|---:|
| Total mismatches | 634 | **636** | +2 |
| MISSING_DECODE | 482 | 480 | −2 |
| FALSE_POSITIVE | 55 | 59 | +4 |
| WRONG_FORMAT | 19 | 23 | +4 |
| WRONG_TEXT | 78 | 74 | −4 |

Small per-image mismatches unchanged at 1; small digest still PASS; default
digest still FAIL (`01ee86d4…`, expected). The +2 are decoder/detection bugs
(Phases 2–6 territory), not a binarizer regression. **636 is the new
non-regression ceiling for Phases 2–6.**

## Phase 2 (Aztec) exit — 2026-06-17

Ported `com.google.zxing.aztec.{detector.Detector, decoder.Decoder}` (plus
`WhiteRectangleDetector`, `MathUtils`, `DefaultGridSampler`/`PerspectiveTransform`)
into `aztec/`. RS already had the Aztec GF fields (2^4/6/8/10/12); added a
GF(2^4) round-trip unit test. Java 3.5.2 is the sole oracle.

Focused Aztec gate (`tools/diff_subset.sh tools/aztec_subset.txt`): **TOTAL 0**
(was 21). All 18 previously-MISSING Aztec decodes now match Java per-image,
including accented payloads carried as ISO-8859-1 binary-shift bytes
(`Histórico`, `lorem-*`, `texte`, `tag`).

A second fix was required to reach TOTAL 0: `decode_datamatrix.c` ignored
`rs_decode`'s return, so two Aztec symbols (`aztec-2/01`, `aztec-2/10`) were
grabbed as garbage DATA_MATRIX before Aztec ran. Java's DataMatrix Decoder
throws `ChecksumException` (→ NotFound) on an uncorrectable block; honoring the
RS result lets the dispatcher fall through to Aztec (`01` → AZTEC) or reject
entirely (`10` → not_found), matching Java. This also reduced DataMatrix false
positives corpus-wide.

Full non-regression (`make test-fidelity`):

| Category | Post-1b ceiling | After Phase 2 | Δ |
|---|---:|---:|---:|
| Total mismatches | 636 | **608** | −28 |
| MISSING_DECODE | 480 | 470 | −10 |
| FALSE_POSITIVE | 59 | 51 | −8 |
| WRONG_FORMAT | 23 | 14 | −9 |
| WRONG_TEXT | 74 | 73 | −1 |

Small per-image unchanged at 1; small digest still PASS
(`04f4a7b4…`); default digest still FAIL (`bef17886…`, expected — resolves in
later phases). No category regressed; FALSE_POSITIVE decreased. New default
ceiling for Phases 3–6: **608**.

## Phase 3 (MaxiCode) exit — 2026-06-18

Ported `com.google.zxing.maxicode.{MaxiCodeReader, decoder.Decoder,
decoder.BitMatrixParser, decoder.DecodedBitStreamParser}` (ZXing 3.5.2) into
`maxicode/`. The reader is fixed-geometry (PURE_BARCODE): it samples the 30×33
module grid from the symbol's enclosing rectangle, no detection/perspective.
The decoder runs GF(2^6) RS correction with the ALL/EVEN/ODD interleave split
(RS field `gf_maxicode`, primitive 0x43, already present) and the SET A–E
shift/latch bitstream parser, including structured-carrier-message modes 2/3
and text modes 4/5. Text is emitted as UTF-8 to match the frozen Java oracle.

Focused MaxiCode gate (`tools/diff_subset.sh tools/maxicode_subset.txt`):
**TOTAL 0** (was 8). All 8 `blackbox/maxicode-1` images now match Java
per-image, including the mode-2/3 structured carrier messages
(`[)>`RS`01`GS…) and the multi-set `mode4-mixed-sets` payload.

A second fix was required: two MaxiCode images (`1.png`, `with-errors.png`)
were being grabbed as `ITF:829459` by the 1D pass before the 2D dispatch
reached MaxiCode. Java's `ITFReader.validateQuietZone` requires a quiet zone
≥ 10× the narrow-line width before the start pattern; the C port checked only
~4×. Tightening it to Java's 10× (faithful to ITFReader) makes the dense
MaxiCode symbol stop yielding a spurious ITF decode, with no false-positive
cost corpus-wide.

Full non-regression (`make test-fidelity`):

| Category | Phase-2 ceiling | After Phase 3 | Δ |
|---|---:|---:|---:|
| Total mismatches | 608 | **600** | −8 |
| MISSING_DECODE | 470 | 465 | −5 |
| FALSE_POSITIVE | 51 | 51 | 0 |
| WRONG_FORMAT | 14 | 11 | −3 |
| WRONG_TEXT | 73 | 73 | 0 |

Small per-image unchanged at 1; small digest still PASS (`04f4a7b4…`); default
digest still FAIL (`e619d451…`, expected — resolves in later phases). No
category regressed; FALSE_POSITIVE held flat. New default ceiling for
Phases 4–6: **600**.

## Phase 4 (RSS Stacked) exit — 2026-06-24

Ported `com.google.zxing.oned.rss.expanded.RSSExpandedReader` and its
supporting classes (`AbstractRSSReader`, `RSSUtils`, `DataCharacter`,
`FinderPattern`, `ExpandedPair`/`ExpandedRow`, `BitArrayBuilder`, and the
`decoders.*` GS1 high-level family: `AbstractExpandedDecoder`,
`GeneralAppIdDecoder`, `FieldParser`, and the `AI01*`/`AnyAIDecoder` set) from
ZXing 3.5.2 into `decode_rss.c`. Java 3.5.2 is the sole oracle.

**Audit finding:** `decode_rss.c` was a full stub, so the *linear* RSS Expanded
path (0/55) was unported too — both `decodeRow` (pair finding + GS1 high-level
decode) and the stacked row accumulator (`storeRow`/`checkRows`/
`isValidSequence`/`removePartialRows`, persisted across the per-image row scan
and `reset()` once per image via `decode_rss_reset()`) were implemented.

Focused gates:

- `diff_subset.sh tools/rss_stacked_subset.txt` → **TOTAL 0** (was 71).
- linear `rssexpanded-1/-2` → TOTAL 2 (was 55); `rssexpanded-3` (117 images,
  not in the original subset) → TOTAL 0. All 243 oracle `RSS_EXPANDED` images
  except 2 rotation variants now match Java per-image.

A fidelity fix was required: RSS was initially run in both the global-histogram
1D pass and the hybrid/rotated/inverted `detect_1d` passes. Java reads 1D only
via `getBlackRow` (GlobalHistogramBinarizer; HybridBinarizer inherits it), so
the extra passes fed the stacked accumulator rows Java never sees, adding 3
`RSS_EXPANDED` false positives (`falsepositives/15`, `partial/21`,
`rss14-2/1`). Scoping RSS to the global-histogram pass holds FALSE_POSITIVE
flat. Residual cost: 2 rotation-variant images (`rssexpanded-2/3_06,4_02`) now
miss, pending a faithful rotated-`getBlackRow` retry in Phase 6.

Full non-regression (`make test-fidelity`):

| Category | Phase-3 ceiling | After Phase 4 | Δ |
|---|---:|---:|---:|
| Total mismatches | 600 | **359** | −241 |
| MISSING_DECODE | 465 | 225 | −240 |
| FALSE_POSITIVE | 51 | 51 | 0 |
| WRONG_FORMAT | 11 | 10 | −1 |
| WRONG_TEXT | 73 | 73 | 0 |

C now decodes 816/1254 (was ~654). Small per-image unchanged at 1; small digest
still PASS (`04f4a7b4…`); default digest still FAIL (`fc7fb9c9…`, expected —
resolves in later phases). No category regressed; FALSE_POSITIVE held flat. RSS-14
remains a stub (out of Phase 4 scope). New default ceiling for Phases 5–6: **359**.

## Phase 5 (Multi-barcode reader) exit — 2026-06-28

Ported `com.google.zxing.multi.GenericMultipleBarcodeReader`
(`decodeMultiple`/`doDecodeMultiple`) and `multi.qrcode.{QRCodeMultiReader,
detector.MultiDetector, detector.MultiFinderPatternFinder}` (ZXing 3.5.2) into
`multi/`. The reader crops the **LuminanceSource** and re-binarizes through the
single-result delegate (mirroring `BinaryBitmap.crop`), recursing around each
result's bounding box; for that, QR (finder centers) and the UPC/EAN 1D decoders
now surface real `ResultPoint`s. A `DecodeResultList` plumbs N results per image,
emitted as N TSV rows sorted by `(format, text)`; an image counts as one decoded
file (matching Java's summary). Java 3.5.2 is the sole behavioral oracle.

For images carrying several QR codes the generic recursion's single-QR
finder-pattern selection cannot isolate one code among the others, so the
dedicated QR-multi reader (`selectMultipleBestPatterns`) is used when it finds
≥2 QR codes; otherwise the generic recursive reader runs (matching the oracle on
every other image).

Focused multi gate (`diff_subset.sh tools/multi_subset.txt`): **TOTAL 1** (was
3). `blackbox/multi-1` (QR+UPC_A) and `blackbox/multi-qrcode-1` (4 QR) now match
Java per-image. The residual is `benchmark/android-1/fail-2.jpg` — see below.

Two decoder-fidelity fixes were required, since routing **every** image through
the recursion exposed c-zxing over-permissiveness on cropped sub-regions:

- **Code93Reader never verified its 2 check characters** — any run of valid
  symbols between two `*` decoded to garbage. Ported Java's
  `checkChecksums` (weighted mod-47). Corpus-wide fix.
- **Sub-crops now use `multi_format_decode_plain`** (no rotate-90/invert
  retries) = Java's plain `MultiFormatReader.decode`. The rotate/invert passes
  are a non-faithful c-zxing extension that false-grabs on cropped margins; the
  depth-0 per-image decode keeps them so the DaCapo digest / decoded-file count
  is unchanged.

Full non-regression (`make test-fidelity`):

| Category | Phase-4 ceiling | After Phase 5 | Δ |
|---|---:|---:|---:|
| Total mismatches | 359 | **341** | −18 |
| MISSING_DECODE | 225 | 226 | +1 |
| FALSE_POSITIVE | 51 | 38 | −13 |
| WRONG_FORMAT | 10 | 3 | −7 |
| WRONG_TEXT | 73 | 74 | +1 |

vs the Phase-4 binary: **21 images closed, 3 broke.** Closed includes multi-1,
multi-qrcode-1, four genuine 1D-multi images (ean13-2/14, ean13-2/20,
upca-3/14, upca-3/16) and 15 images the Code93 checksum fix de-falsed
(`falsepositives*`, `partial/*`, `code39-3/14`, `qrcode-5/18`, `upca-4/3`).
Small per-image unchanged at 1; small digest still PASS (`04f4a7b4…`); default
digest still FAIL (`e9e84d4a…`, expected). FALSE_POSITIVE decreased; no category
exceeded its ceiling. New default ceiling for Phase 6: **341**.

### Deferred to Phase 6 (1D scan / per-row-decode fidelity on crops)

These four residuals all stem from c-zxing's 1D row-scan order and per-row
decode diverging from Java on **re-binarized recursion crops** — the per-row
`GlobalHistogramBinarizer` path, not the hybrid matrix Phase 1b validated. They
are decoder/detection-robustness items, not multi-reader bugs:

- `benchmark/android-1/fail-2.jpg` (the lone small-size mismatch): Java emits a
  **phantom** `UPC_E 10315514` — a partial read of the single UPC-A barcode in a
  re-binarized crop at y=219. c-zxing's UPCEReader produces nothing for that
  region under any crop/orientation tried, so the multi reader cannot surface
  it. Small per-image stays 1 until a faithful UPCEReader/1D-scan port.
- `blackbox/ean13-1/4`, `blackbox/ean13-2/23`, `blackbox/upca-2/19`:
  single-barcode images where a recursion crop re-reads the barcode as a
  *different* checksum-valid EAN_13/UPC_A (e.g. above-crop yields a spurious
  `EAN_13 6576024668778`) where Java's scan re-reads the **same** code (deduped).
  Over-decodes by 1 row each — to be closed by a faithful 1D row-scan order.

## Phase 6 re-baseline — 2026-06-28

Re-measured at the start of Phase 6 (HEAD = Phase 5 exit, `0f6be52`). The plan's
"~280" residual figure is arithmetic and stale; the real residual after Phases
2–5 is **341**, unchanged from the Phase-5 exit ceiling (the re-baseline is a
confirmation, not a new measurement):

```
Total mismatches: 341
  MISSING_DECODE     226
  FALSE_POSITIVE     38
  WRONG_FORMAT       3
  WRONG_TEXT         74
```

### Category × directory histogram (drives Task order)

```
  36 MISSING_DECODE blackbox/upce-2
  23 WRONG_TEXT     blackbox/pdf417-2
  21 MISSING_DECODE blackbox/ean13-1
  14 MISSING_DECODE blackbox/datamatrix-2
  13 WRONG_TEXT     blackbox/qrcode-2
  13 WRONG_TEXT     blackbox/pdf417-3
  13 WRONG_TEXT     blackbox/pdf417-1
  13 MISSING_DECODE blackbox/upca-1
  11 MISSING_DECODE blackbox/upca-2
  11 MISSING_DECODE blackbox/qrcode-3
  10 FALSE_POSITIVE blackbox/partial
   9 MISSING_DECODE blackbox/rss14-2
   9 MISSING_DECODE blackbox/qrcode-6
   8 MISSING_DECODE blackbox/upce-3
   8 MISSING_DECODE blackbox/upca-5
   7 MISSING_DECODE blackbox/upca-4
   6 MISSING_DECODE blackbox/rss14-1
   6 MISSING_DECODE blackbox/qrcode-4
   6 MISSING_DECODE blackbox/datamatrix-3
   6 FALSE_POSITIVE blackbox/falsepositives-2
   5 WRONG_TEXT     blackbox/itf-1
   5 MISSING_DECODE blackbox/ean13-2
   5 FALSE_POSITIVE blackbox/upca-5
   … (long tail across qrcode/pdf417/code*/datamatrix/falsepositives)
```

### Root-class rollup (sets Task order — largest cluster first)

| Root class | Approx images | Category | Lever |
|---|---:|---|---|
| 1D UPC/EAN/UPC-E scan fidelity (`upce-*`, `upca-*`, `ean13-*`) | ~118 | MISSING_DECODE | Task 3 (6c) — `OneDReader.doDecode` row-stepping + `getBlackRow` |
| PDF417 text (`pdf417-1/2/3`) | ~50 | WRONG_TEXT | Task 5 (6e) — PDF417 text/ECI |
| QR detection + charset (`qrcode-*`) | ~46 | MISSING_DECODE + WRONG_TEXT | Task 3/5 — QR detect harder; `guessEncoding` |
| DataMatrix (`datamatrix-2/3`, `-1`) | ~24 | MISSING_DECODE + WRONG_TEXT | Task 5/6e |
| RSS-14 (`rss14-1/2`) | ~15 | MISSING_DECODE | out-of-scope stub (RSS-14 not ported) |
| False positives (`partial`, `falsepositives*`, `upca-4/5`, `ean13-*`) | ~34 | FALSE_POSITIVE | Task 4 (6d) |
| ITF text (`itf-1`) | 5 | WRONG_TEXT | Task 5 |

The dominant cluster is the 1D UPC/EAN/UPC-E MISSING_DECODE tail (~118), exactly
the root class the Phase-5 diagnosis fingered (1D row-scan order + per-row
`GlobalHistogramBinarizer.getBlackRow` diverging from Java on re-binarized
recursion crops). WRONG_FORMAT is already down to 3, so the 6a pass-ordering
audit (Task 2) has little room. **Order: Task 3 (1D scan) first.**

## Progress invariant for later phases

No phase may commit numbers worse than the current ceiling, per category.

| Gate | Phase-0 | Post-1b ceiling | Target (end of Phase 7) |
|---|---|---|---|
| Small digest | PASS | PASS | PASS (unchanged) |
| Default digest | FAIL (c786128e…) | FAIL (01ee86d4…) | PASS (4d8f1787…) |
| Small per-image mismatches | 1 | 1 | 0 |
| Default per-image mismatches | 634 | 636 | 0 |

After Phase 5 the default ceiling is **341** (FALSE_POSITIVE 38); small per-image
is still 1 (the `android-1/fail-2.jpg` phantom UPC_E, deferred to Phase 6).

## Phase 6 progress — Task 3 (6c) landed, 2026-07-01

Default per-image mismatches **341 → 196** across four commits this session;
every category held at or below its post-Phase-5 ceiling throughout, and the
small gate stayed byte-exact (digest `04f4a7b4…`, per-image **1 → 0** — the
`android-1/fail-2.jpg` phantom UPC_E is now closed).

| Category | Phase-5 ceiling | Now |
|---|---:|---:|
| MISSING_DECODE | 226 | 113 |
| FALSE_POSITIVE | 38 | 10 |
| WRONG_FORMAT | 3 | 0 |
| WRONG_TEXT | 74 | 73 |
| **Total** | **341** | **196** |

Root causes fixed (all faithful ports of ZXing 3.5.2, verified against the
bundled jar — including confirming C's per-row `getBlackRow` bits are
byte-identical to Java's before touching the decoder):

1. **`find_start_guard` misalignment (the big one, −98 MISSING).** The
   hand-rolled scan kept sliding one window when a `START_END_PATTERN` match
   lacked a quiet zone, instead of restarting a fresh `findGuardPattern` from
   `nextStart` the way `UPCEANReader.findStartGuardPattern` does. It mis-aligned
   past the correct guard, so EAN-13/EAN-8/UPC-A/UPC-E read the wrong digits and
   returned not_found on all but pristine scans (C decoded `upce-2/01` on 0 rows
   vs Java's 86/240). Rewrote to mirror Java; factored a `patternStart`-aware
   `find_guard_pattern_from`.
2. **UPC-E end guard `whiteFirst` + quiet-zone reject.** `UPCEReader.decodeEnd`
   uses `findGuardPattern(..., whiteFirst=true)`; and `decodeRow` REJECTS when
   `quietEnd >= row.getSize()` (was clamping → partial/edge false positives).
3. **1D only via `getBlackRow`.** Dropped the non-faithful hybrid-matrix 1D pass
   and the rotate/invert extra passes; `MultiFormatOneDReader` always reads the
   inherited `GlobalHistogramBinarizer.getBlackRow`, never `getBlackMatrix()`.
   `GenericMultipleBarcodeReader` uses one plain delegate at every depth.
4. **`findGuardPattern` `getNextUnset/getNextSet` skip** added for fidelity.

**Remaining 196 is now 2D-dominated** (Task 3 for 1D UPC/EAN is effectively
done): PDF417 WRONG_TEXT ~49 (`pdf417-1/2/3`), QR MISSING+WRONG_TEXT ~46
(`qrcode-*`, incl. `qrcode-2` byte-mode charset ×13), DataMatrix MISSING ~21
(`datamatrix-2/3`), RSS-14 MISSING ~14 (`rss14-1/2`), residual 1D MISSING ~20
(`code39/93/128/codabar`), FALSE_POSITIVE 10 (`partial`, `qrcode-1`). Next levers:
Task 5 (PDF417 text + QR `guessEncoding`) and the residual 1D/RSS scan.

## Phase 6 update — 1D decoders complete, 2D remains (2026-07-01, cont.)

Default per-image mismatches **196 → 175** in a second pass this session,
finishing the 1D formats. Every category still at/below ceiling; small byte-exact
(digest `04f4a7b4…`, per-image 0).

| Category | Now |
|---|---:|
| MISSING_DECODE | 97 |
| FALSE_POSITIVE | 10 |
| WRONG_FORMAT | 0 |
| WRONG_TEXT | 68 |
| **Total** | **175** |

1D fixes landed (all faithful ZXing 3.5.2 ports, verified against the bundled jar):
- **ITF**: `END_PATTERN_REVERSED` is the 2D `{{N,N,w},{N,N,W}}` matched on the
  reversed row (C had the single reversed `{W,N,N}` → `find_end` always failed and
  the decoder returned partials); rewrote `decodeEnd`/`decodeMiddle` to fail
  rather than return a partial; `MAX_INDIVIDUAL_VARIANCE` 0.7→0.78.
- **Code93**: the whole character-width table was hand-guessed and wrong
  (including the `*` guard); regenerated from `CHARACTER_ENCODINGS`.
- **Code39**: `findAsteriskPattern` slid by 2 instead of 1; the `*` quiet-zone
  check rejected `quietStart<0` instead of clamping to 0 (Java `Math.max(0,…)`);
  replaced the averaging `toNarrowWidePattern` with Java's iterative one.
- **Code128**: start quiet zone used the full pattern width and rejected when
  negative; Java uses half width clamped to 0.
- **PDF417 numeric compaction** (`decodeBase900toBase10`) implemented (blocked by
  codeword extraction, so metric-neutral for now).

**Remaining 175 is 2D-only** (1D is done except the RSS-14 stub and a few
multi-barcode second-symbol misses):
- **PDF417 ~58** WRONG_TEXT/MISSING — column-major codeword extraction / RS
  yields wrong codewords (e.g. `pdf417-2/01` → text "GS", never reaching the 902
  numeric latch). The high-level parser is now correct; extraction is the blocker.
- **QR ~46** — detection MISSING (`qrcode-3/4/6/1/5` ~35) plus `qrcode-2` ×13
  WRONG_TEXT (Shift-JIS byte mode; needs `StringUtils.guessEncoding` + a
  Shift-JIS→Unicode table).
- **DataMatrix ~24** — `datamatrix-2/3` detection MISSING (~20) + `datamatrix-1`
  ×3 WRONG_TEXT (codeword/EOM bugs).
- **RSS-14 ~14** — `decode_rss14_row` is an intentional stub (out of scope).
- **Code128 FNC4 ×1** (`code128-1/6`, extended-ASCII), a few multi-barcode
  second-symbol misses, `codabar-1` ×2 (simplified decoder), FALSE_POSITIVE 10.
