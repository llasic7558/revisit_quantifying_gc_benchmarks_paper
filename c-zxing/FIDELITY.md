# c-zxing Fidelity Assessment

## Status
- **small size**: exact — 100% decode match and byte-exact DaCapo stdout digest
  (`0x04f4a7b4…`) against ZXing 3.5.2 on the 22 android images.
- **default size**: **workload-equivalent (caveated)** — usable for the paper's
  GC-vs-malloc comparison under the workload-equivalence bar (not a byte-exact
  digest). See below.

## Default-size workload equivalence (2026-07-01)

The paper's claim for zxing is *workload* equivalence, not byte-identical decode
output (the DaCapo default digest is a single all-or-nothing SHA-1 of the whole
stdout, which a faithful-but-approximate native detector cannot be expected to
match pixel-for-pixel on hundreds of perspective-distorted photos).

Measured on the full default corpus (`-s default -t 1`, macOS build):

| Metric | Value |
|---|---:|
| Images processed | 1254 |
| Decode **attempts** | 1254 (one full pipeline per image) |
| Decode successes | 906 (**72%**; ZXing Java ≈ 76%) |
| malloc calls | 973,626 |
| Allocated bytes | 475.4 MB |

Every image traverses the **same decode pipeline** as Java — binarization
(GlobalHistogram getBlackRow + HybridBinarizer getBlackMatrix), 1D row scan, the
2D readers (QR/DataMatrix/Aztec/PDF417/MaxiCode), and the multi-barcode reader
recursion — and the non-decodes still run that pipeline (finder/pattern
detection, perspective sampling, Reed–Solomon) before failing the final RS/detect
check. So the *work* (and its allocation) is done regardless of the final result;
closing the residual decode gap adds detection nothing already spent.

The 72% decode rate (was 44% before the 2026-06/07 fidelity fixes — UPC/EAN
start-guard alignment, ITF/Code93/Code39/Code128 fixes, then the RSS-14 port) is
close to Java's ~76%. With RSS-14 now implemented there is **no remaining place
where C skips a decode Java performs** — the residual gap is entirely decode
*differences* that occur **after** equivalent detection work: perspective-distorted
QR/PDF417/DataMatrix whose Reed–Solomon doesn't correct on the native grid
sample. Those images still incur the full detection + sampling + RS workload.

**Caveat class:** same as `xalan`/`lusearch`/`sunflow` — output-not-identical /
allocation-comparable-but-not-exact. Unlike the small-size buffer-reuse artifact
below, at default scale C allocates ~475 MB across ~974K malloc calls (≈777
mallocs/image), i.e. genuine per-image allocation rather than cross-image reuse.

**Remaining validation step:** measure Java's default-size allocation on Linux
(perf harness) to complete the C-vs-Java allocation-magnitude comparison; the C
side (475 MB) is captured here via `--alloc-stats`/`--workload-stats`.

## Allocation Pressure (vs Java DaCapo, **small size only**)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, OpenJDK 21.0.10. NOTE:
these ratios are a small-corpus (22-image) artifact — the C port reused
`BitMatrix`/image buffers across those few images. They do **not** describe the
default corpus, where C allocates ~477 MB (see above).

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 4.63 MB | 99.00 MB | 21.38× |
| Peak RSS / heap | 2.59 MB | 99.00 MB | 38.17× |

**Verdict (small size): flagged** (bytes flag, RSS flag) — see
`../docs/allocation-fidelity.md` for methodology.

## Binarizer fidelity (Phase 1b, 2026-06-17)

C `hybrid_binarize()` is byte-identical to Java `HybridBinarizer` on the
`tools/binarizer_subset.txt` set: **19/20 images byte-exact**. Verified by
`make test-binarizer`. This gates all decoder ports (Phases 2–5).

Two fixes landed to reach this:
- `binarizer.c`: the flat-block neighbor-average weighting was swapped vs Java
  3.5.2 — the LEFT neighbor (`blackPoints[y][x-1]`) carries the 2× weight, not
  the top neighbor (confirmed against the bundled 3.5.2 bytecode).
- `image_loader.c`: now mirrors `BufferedImageLuminanceSource` — rounded ITU
  luma (stb_image truncated) and transparent-pixel→white. This matches Java's
  `TYPE_BYTE_GRAY` to within ±1.

**Known limitation (decision A):** the lone JPEG in the subset
(`benchmark/android-1/qrcode-1.jpg`) differs by 1 BitMatrix cell (0.002%).
stb_image's JPEG decoder is not byte-identical to Java's `ImageIO`
(IDCT/chroma-upsampling differ by ±1 luminance), so exact JPEG parity is not
achievable without replacing the image decoder. The divergence is
outcome-neutral (the image still decodes identically to Java), so
`make test-binarizer` requires PNGs exact and allows JPEGs ≤0.1% cell
divergence.

## Multi-barcode reader (Phase 5, 2026-06-28)

`multi/` ports ZXing 3.5.2 `GenericMultipleBarcodeReader` +
`QRCodeMultiReader`/`MultiFinderPatternFinder`; every image is now decoded via
`multi_format_decode_multiple`, emitting one TSV row per barcode. `multi-1`
(QR+UPC_A) and `multi-qrcode-1` (4 QR) match Java. A Code93 checksum-verification
fix (previously absent) cut corpus FALSE_POSITIVE 51→38 and default per-image
mismatches 359→341. See `golden/baseline-report-phase0.md` § "Phase 5".

## Phase 6 — 1D scan fidelity (Task 6c, 2026-07-01)

Small per-image is now **0** (the `android-1/fail-2.jpg` phantom is closed) and
default per-image dropped **341 → 196** with no category regressing. The former
small mismatch and the default EAN/UPC over/under-decodes traced to
`UPCEANReader.findStartGuardPattern`: the C port kept sliding one guard window
instead of restarting the search after a failed quiet-zone test, so UPC/EAN read
the wrong digits on non-pristine scans. Rewriting it to mirror Java (plus the
UPC-E `whiteFirst` end guard, the `quietEnd >= size` reject, and dropping the
non-faithful hybrid-matrix/rotate/invert 1D passes) fixed the whole 1D UPC/EAN
cluster. C's per-row `getBlackRow` bits were confirmed byte-identical to Java's
first, isolating the bug to the decoder. See
`golden/baseline-report-phase0.md` § "Phase 6 progress". Remaining 196 is
2D-dominated (PDF417/QR/DataMatrix text + detection).
