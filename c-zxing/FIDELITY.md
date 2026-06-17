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
