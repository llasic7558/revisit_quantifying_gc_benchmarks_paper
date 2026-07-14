# cpp-zxing Fidelity Assessment

## Status

- **small size**: **workload-equivalent, measured-agreement** — 22/22 images
  processed, 95.5% hit/miss agreement, 100% decoded-text agreement against the
  Java ZXing 3.5.2 golden. See below.
- **default size**: not yet measured — stub, see "Default-size" section.

## Claim boundary

`cpp-zxing` is a thin harness over the vendored **`zxing-cpp`** library — a
from-scratch **reimplementation** of a newer ZXing lineage, not a line-by-line
port of DaCapo's bundled ZXing **3.5.2** (unlike `c-zxing`, which ports the
3.5.2 Java algorithms directly to C). Because the underlying decode
algorithms differ (different binarizer heuristics, different finder-pattern
tolerances, a different codebase entirely), this port is **not** expected to
be byte-exact or even format-string-identical against the 3.5.2 golden. The
bar for this gate is therefore **measured agreement**:

1. **hit/miss agreement** — does `zxing-cpp` find *a* barcode on the same
   images where Java 3.5.2 does (and fail on the same images where Java
   fails)?
2. **decoded-text agreement** — on images both decode, does the extracted
   payload text match?

The bar deliberately does **not** compare the format-name string: `zxing-cpp`
emits enum names like `QRCode`/`UPC-A` while Java 3.5.2 emits
`QR_CODE`/`UPC_A` — a naming-convention divergence between the two codebases
that is expected and orthogonal to correctness.

## Workload equivalence and GC claim boundary

This port preserves the **workload** (the barcode-detection pipeline and its
allocation patterns) but not JVM object layout, JIT, or runtime services.
Therefore, timing and allocation comparisons against Java are **not** a clean
isolation of GC cost — the port is workload-equivalent and allocation-comparable,
in the same caveat class as the repo's other non-exact ports (`xalan`, `lusearch`,
`sunflow`, `c-zxing`).

## Reproduction

```bash
cd benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j --target cpp_zxing
cd cpp-zxing
python3 -m pytest test_cpp_zxing_equivalence.py -v -s
```

(or via ctest: `ctest --test-dir build -R cpp_zxing_equivalence_small --output-on-failure`)

The test regenerates the Java golden on each run by compiling and executing
`c-zxing/JavaZxingDecoder.java` against
`dacapo-23.11-MR2-chopin/jar/zxing/javase-3.5.2-jar-with-dependencies.jar`
over the `small` corpus (`dat/zxing/benchmark`, 22 images), then runs
`build/cpp-zxing/cpp_zxing -s small -o <tmp>.tsv` and scores hit/miss +
decoded text per image (keyed by `<dir>/<stem>`, collapsing zxing-cpp's
possible multi-barcode-per-image rows to "found" if any row for that image
decoded).

## Measured results (small size, 2026-07-14, macOS build)

| Metric | Value | Threshold | Result |
|---|---:|---:|:---:|
| Images processed (Java / cpp) | 22 / 22 | 22 / 22 | pass |
| Hit/miss agreement | 21/22 = **95.5%** | ≥ 85% | pass |
| Decoded-text agreement (both-decoded set, 17 images) | 17/17 = **100%** | ≥ 85% | pass |

Both gates passed comfortably above threshold — no threshold adjustment was
needed; the `HIT_MISS_MIN` / `TEXT_MATCH_MIN` = 0.85 values from the plan are
used as-is (not weakened to fit an observed shortfall).

One image is a hit/miss disagreement (Java 3.5.2 and `zxing-cpp` differ on
whether that single image decodes at all); of the 17 images both tools agree
decode successfully, the extracted text matches on all 17 (100%). This is
consistent with the broader `zxing-cpp`-vs-3.5.2 reimplementation gap
documented for `c-zxing`'s own default-size caveat (different detection
heuristics occasionally flip a marginal image's hit/miss outcome), while text
extraction is exact whenever both agree a barcode was found.

## JPEG stb-vs-ImageIO ±1 caveat (carried from `c-zxing`)

`c-zxing`'s own fidelity work (`c-zxing/FIDELITY.md`, "Binarizer fidelity")
found that `stb_image`'s JPEG IDCT/chroma-upsampling is not byte-identical to
Java's `ImageIO` — luminance values can differ by ±1 on JPEG source images
(the PNG/GIF/BMP corpus images are unaffected). `cpp-zxing`'s `ImageLoad.cpp`
reuses `stb_image.h` (see below) for image decoding, so the same ±1 JPEG
luma caveat applies here. In practice this has not flipped any hit/miss or
text-match outcome in the `small` corpus measurement above, but it is a known
source of divergence for JPEG images at any corpus size.

## Luma conversion formula

`cpp-zxing/ImageLoad.cpp` (`rgba_to_luma`) implements the rounded ITU-601
luma formula, matching Java's `BufferedImageLuminanceSource` /
`c-zxing/image_loader.c:33` **exactly** (per the "follow what Java does"
design decision — this is *not* the naive `(77*R+150*G+29*B+128)>>8`
approximation some early planning notes referenced):

```c
int gray = (r * 19595 + g * 38470 + b * 7471 + 32768) >> 16;
```

with a `> 255` clamp and transparent pixels (`a == 0`) mapped to white (255),
mirroring `BufferedImageLuminanceSource`'s handling of alpha. This is the
same formula `c-zxing` uses and was verified to be byte-identical rounding
behavior against Java's fixed-point luma computation.

## Default-size workload equivalence

**Stub — to be filled in Task 7.** Task 7 will measure `cpp-zxing` on the
full DaCapo `default` zxing corpus (~1254 images) and report hit/miss %,
decoded-text %, and allocation stats (`--alloc-stats`), following the same
measured-agreement methodology as `c-zxing/FIDELITY.md`'s "Default-size
workload equivalence" section.
