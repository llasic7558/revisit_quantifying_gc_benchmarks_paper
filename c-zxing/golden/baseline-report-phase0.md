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

## Progress invariant for later phases

No phase may commit numbers worse than these, per category.

| Gate | Baseline | Target (end of Phase 7) |
|---|---|---|
| Small digest | PASS | PASS (unchanged) |
| Default digest | FAIL (c786128e…) | PASS (4d8f1787…) |
| Small per-image mismatches | 1 | 0 |
| Default per-image mismatches | 634 | 0 |
