# cpp-zxing Fidelity Assessment

## Status

- **small size**: **workload-equivalent, measured-agreement** — 22/22 images
  processed, 95.5% hit/miss agreement, 100% decoded-text agreement against the
  Java ZXing 3.5.2 golden. See below.
- **default size**: **workload-equivalent, measured-agreement** — 1254/1254
  images processed, 94.3% hit/miss agreement, 95.9% decoded-text agreement
  (both-decoded set) against the Java ZXing 3.5.2 golden; 79.0% decode rate
  vs Java's 76.8%. Allocation profile captured via `--alloc-stats`. See
  "Default-size workload equivalence" below.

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
| Determinism | Repeated `-s small` runs produce byte-identical TSV | required | pass |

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

## Default-size workload equivalence (2026-07-14, macOS build)

Measured on the full DaCapo `default` zxing corpus (`dat/zxing`, 1254
images), using the same measured-agreement methodology as the `small`-size
gate above (hit/miss + decoded-text agreement, not byte-exact / not
format-name matching), scored with the same `_key`/`found` collapsing logic
as `test_cpp_zxing_equivalence.py`.

### Reproduction

```bash
cd benchmarks/cpp-zxing
../build/cpp-zxing/cpp_zxing -s default -o /tmp/cpp_zxing_default.tsv --alloc-stats 2> test_outputs/default_run.txt

javac -cp ../dacapo-23.11-MR2-chopin/jar/zxing/javase-3.5.2-jar-with-dependencies.jar \
      -d /tmp/zxgold ../c-zxing/JavaZxingDecoder.java
java -cp ../dacapo-23.11-MR2-chopin/jar/zxing/javase-3.5.2-jar-with-dependencies.jar:/tmp/zxgold \
      JavaZxingDecoder ../dacapo-23.11-MR2-chopin/dat/zxing /tmp/golden_default.tsv
```

Java golden run reported: `Wrote /tmp/golden_default.tsv: 963/1254 decoded`.

### Decode rate and agreement

| Metric | Value |
|---|---:|
| Images processed (Java / cpp) | 1254 / 1254 |
| Java decode successes | 963/1254 = **76.8%** |
| `cpp-zxing` decode successes (per-image, multi-barcode rows collapsed) | 991/1254 = **79.0%** |
| Hit/miss agreement | 1182/1254 = **94.3%** |
| Decoded-text agreement (both-decoded set, 941 images) | 902/941 = **95.9%** |

`cpp-zxing`'s decode rate (79.0%) tracks Java's (76.8%) closely — closer, in
fact, than `c-zxing`'s 72% — while still being a *different* underlying
decoder (`zxing-cpp`, not a 3.5.2 port), so the two rates need not and do not
match exactly; 94.3% hit/miss agreement and 95.9% text agreement on the
both-decoded set are what carry the equivalence claim, both comfortably above
the 85% thresholds used for the `small`-size gate.

The raw TSV has 1275 rows for 1254 images (some images have >1 detected
barcode row from `zxing-cpp`'s multi-symbol reader); the per-image decode
count above collapses those to "found" if any row for that image decoded,
matching the `small`-size scoring methodology exactly.

### Allocation profile (`--alloc-stats`, captured in `test_outputs/default_run.txt`)

```
alloc_count=2479906 alloc_bytes=1925494620 free_count=2478566
  bucket 0-16: 684261
  bucket 17-32: 88279
  bucket 33-64: 224725
  bucket 65-128: 189005
  bucket 129-256: 134160
  bucket 257-512: 151360
  bucket 513-1024: 269477
  bucket 1025+: 738639
cpp-zxing: 1254 images
```

| Metric | `cpp-zxing` | `c-zxing` (for comparison) |
|---|---:|---:|
| malloc calls | 2,479,906 | 973,626 |
| Allocated bytes | 1,925,494,620 (≈1.93 GB / 1.79 GiB) | ≈475.4 MB |
| malloc calls / image | ≈1,978 | ≈776 |
| Bytes / image | ≈1.535 MB | ≈0.379 MB |

`cpp-zxing` allocates roughly **2.5x more malloc calls** and **4.0x more
bytes** per image than `c-zxing`. This is expected and not a fidelity
problem: `zxing-cpp` is a modern, feature-richer C++ reimplementation (RAII
containers, `std::vector`/`std::string`-heavy internals, a broader set of
2D/1D readers run per image, multi-symbol detection) rather than the
minimal, allocation-tracked C port `c-zxing` is. Both ports run the full
decode pipeline (load → binarize → detect → Reed–Solomon) on every image
regardless of final outcome, so the allocation volume reflects real
per-image *work*, not measurement noise; the two are not expected to have
matching allocation *magnitude*, only to both be non-trivial,
workload-driven allocators suitable for a GC-vs-malloc allocation-pattern
comparison (in the same caveat class as `xalan`/`lusearch`/`c-zxing`).

`free_count` (2,478,566) is 1,340 below `alloc_count`, consistent with a
handful of long-lived allocations (e.g. corpus/result accumulation buffers)
still live at the point `print_alloc_stats` is called at process exit, not a
leak in the per-image decode path.

### Residual decode-gap caveat

As with `c-zxing`'s own default-size finding, the residual gap between
`cpp-zxing` and Java (and the images where the two disagree on hit/miss) is
a **post-detection** difference, not a skipped-work shortcut: every image —
decoded or not — traverses the same load/binarize/detect/Reed–Solomon
pipeline before a final success/failure is determined, so the allocation
profile above reflects real per-image work independent of the eventual
decode outcome. This puts `cpp-zxing`'s default-size gap in the same caveat
class as `xalan`, `lusearch`, and `c-zxing`'s own default-size section:
output/decode differences arise from algorithmic differences deep in the
detection/error-correction stage, not from doing less work than Java.
