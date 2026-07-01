# c-zxing Fidelity Assessment

## Status: INCLUDED at small size only (with allocation-pressure caveat)

100% decode match against ZXing Java on the 22 android images at small size.
At default size the C port hits a 44% vs 76% decode gap (missing Aztec /
MaxiCode formats) — see `../C_BENCHMARKS.md`.

## Allocation Pressure (vs Java DaCapo, small size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, OpenJDK 21.0.10.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 4.63 MB | 99.00 MB | 21.38× |
| Peak RSS / heap | 2.59 MB | 99.00 MB | 38.17× |

**Verdict: flagged** (bytes flag, RSS flag) — see
`../docs/allocation-fidelity.md` for methodology.

The C port reuses `BitMatrix` and image-buffer allocations across the 22
images; Java's ZXing pipeline instantiates per-image. Output decodes are
identical; allocator workloads are not.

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
