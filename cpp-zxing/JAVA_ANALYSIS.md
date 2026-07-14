# cpp-zxing: Java Workload Analysis

## 1. DaCapo Entry Point

The DaCapo `zxing` benchmark decodes a corpus of barcode photographs with the
**bundled ZXing 3.5.2** library (`javase-3.5.2-jar-with-dependencies.jar`). The
golden-reference harness used for validation throughout this repo is
`c-zxing/JavaZxingDecoder.java`, invoked (per `c-zxing/test_zxing_equivalence.py`)
as:

```
javac -cp javase-3.5.2-jar-with-dependencies.jar JavaZxingDecoder.java
java  -cp javase-3.5.2-jar-with-dependencies.jar:. JavaZxingDecoder <input-dir> <output-tsv>
```

Per image, the Java pipeline is:

```java
var image  = ImageIO.read(file);
var source = new BufferedImageLuminanceSource(image);
var bitmap = new BinaryBitmap(new HybridBinarizer(source));
var reader = new MultiFormatReader();
Result result = reader.decode(bitmap, hints);   // hints: TRY_HARDER, POSSIBLE_FORMATS=all
```

`cpp-zxing` mirrors this exactly: `ReadBarcodes(ImageView, ReaderOptions)` from
vendored zxing-cpp's `ReadBarcode.h` (see §4) is the harness-side analogue of
`MultiFormatReader.decode(...)`.

## 2. Library Versions and the Fidelity Delta

| | Version | Language | Maintainer status |
|---|---|---|---|
| Java reference (bundled by DaCapo) | **ZXing 3.5.2** (`com.google.zxing`, "zxing-core") | Java | Original project; largely dormant since ~2022 |
| This port (vendored) | **zxing-cpp v2.3.0**, tag `v2.3.0`, commit `d6068bcebeb8fd9f0d35a99b00d202be86a14dbe` | C++17 | Actively maintained C++ re-implementation/fork by the ZXing community (Axel Waggershauser et al.) |

`zxing-cpp` is **not** a line-for-line port of `com.google.zxing`; it is an
independent, algorithmically-related re-implementation that has diverged
substantially since it forked from the Java codebase years ago (finder-pattern
detection, perspective/grid sampling, binarization heuristics, and per-format
decoders have all been reworked and, in several cases, extended past what
ZXing 3.5.2 supports — e.g. Micro QR, rMQR, DX Film Edge, and a GS1 DataBar
Limited reader that did not exist in 3.5.2). Concretely, compared to what
`c-zxing` already had to reverse-engineer against the 3.5.2 bytecode
(`c-zxing/FIDELITY.md` §"Binarizer fidelity", §"Multi-barcode reader"):

- **Binarization**: zxing-cpp's `HybridBinarizer`/`GlobalHistogramBinarizer` are
  re-implementations of the same published algorithm, not byte-identical to
  3.5.2's Java implementation (which `c-zxing` had to hand-port, including a
  transposed neighbor-weighting bug fix — see `c-zxing/FIDELITY.md`). No such
  hand-port is needed here since we link the real (if independently evolved)
  algorithm, but "independently evolved" is itself the fidelity risk: exact
  per-pixel threshold decisions are not guaranteed to match 3.5.2.
- **Format naming**: zxing-cpp renamed `RSS_14` → `DataBar` and
  `RSS_EXPANDED` → `DataBarExpanded` (`core/src/BarcodeFormat.h`). The DaCapo
  `.txt`/golden convention used by `c-zxing` and the paper's scoring records
  **decoded text and hit/miss**, not the format label (see §7) — this
  divergence is therefore not a scoring hazard, only a display/labeling one.
- **Multi-symbol decoding**: 3.5.2's Java side uses
  `GenericMultipleBarcodeReader` (a `MultiFormatReader` wrapped to retry after
  masking each found region); zxing-cpp's `ReadBarcodes()` has multi-symbol
  detection built into the core reader loop (`ReaderOptions::maxNumberOfSymbols`,
  default 0xff). The *goal* (find all barcodes in one image) is equivalent, but
  the search order and region-exclusion strategy differ, so which barcode is
  found "first" in a multi-symbol image is not guaranteed to match Java's
  enumeration order.
- **Net risk**: **workload-equivalent, not decode-identical.** `c-zxing`'s own
  validated bar is 100% match at `small` and ~72% vs Java's ~76% decode rate at
  `default` (`c-zxing/FIDELITY.md`); `cpp-zxing`, built on a more capable,
  actively-maintained decoder, is expected to reach comparable-or-better
  hit/miss agreement, but must still be validated against the same
  `HIT_MISS_AGREEMENT_MIN=0.85` / `TEXT_MATCH_MIN=0.85` bars once Decode
  (Task 4/5) exists — this scaffold task makes no fidelity claim yet.

## 3. Corpus

DaCapo's `dat/zxing/` directory (relative to `dacapo-23.11-MR2-chopin/`):

| Subdirectory | Role | Image count |
|---|---|---|
| `dat/zxing/benchmark/` (`android-1/`, `android-2/`) | `-s small` corpus | **22** |
| `dat/zxing/blackbox/` (per-format subdirs: `qrcode-*`, `upca-*`, `pdf417-*`, `datamatrix-*`, `aztec-*`, `maxicode-*`, `rss14-*`, `rssexpanded*`, `multi-*`, `falsepositives*`, `unsupported`, `partial`, `inverted`, etc.) | additional `-s default` images | 1,231 |
| `dat/zxing/golden/qrcode/` | additional `-s default` image | 1 |
| **Total under `dat/zxing/`** | `-s default` corpus (recursive walk of the whole tree) | **1,254** |

Counts verified directly against the checked-out DaCapo data
(`find dat/zxing/benchmark -type f \( -iname '*.jpg' -o -iname '*.png' -o -iname '*.gif' -o -iname '*.bmp' \) | wc -l` → 22;
same walk over all of `dat/zxing/` → 1254), matching `c-zxing/FIDELITY.md`'s
stated 22 (small) and 1254 (default, all decodes attempted) figures and
`c-zxing/zxing.c`'s size-preset resolution (`small` → `dat/zxing/benchmark`,
`default` → `dat/zxing` recursively).

## 4. Pipeline Stages (mirrors `c-zxing` Phases 1–5)

1. **Corpus enumeration** — recursively walk the size-appropriate root
   (`benchmark/` or all of `dat/zxing/`), filtering to
   `.jpg`/`.jpeg`/`.png`/`.gif`/`.bmp`, sorted for determinism (matches Java's
   `Files.walk(...).sorted()`).
2. **Image load** — decode the file to pixels (stb_image or platform decoder),
   RGBA → grayscale via the same rounded ITU-R luma convention `c-zxing`
   validated against `BufferedImageLuminanceSource` (§6 below), producing an
   `ZXing::ImageView` over an `ImageFormat::Lum` (single 8-bit luma plane)
   buffer — the counterpart of Java's `TYPE_BYTE_GRAY` `BufferedImage`.
3. **Binarize** — zxing-cpp's `HybridBinarizer`/`GlobalHistogramBinarizer`
   (selected internally per reader), analogous to Java's
   `HybridBinarizer(LuminanceSource)`.
4. **1D / 2D readers** — the full format set enabled via
   `ReaderOptions::setFormats(BarcodeFormat::Any)`, mirroring Java's
   `POSSIBLE_FORMATS = EnumSet.allOf(BarcodeFormat.class)` hint. `TryHarder`
   is set to `true` on both sides (`opts.setTryHarder(true)` /
   `DecodeHintType.TRY_HARDER`), matching the extra detection passes
   (rotation, harder thresholding) DaCapo's workload exercises.
5. **Multi reader** — `ZXing::ReadBarcodes(view, opts)` returns every barcode
   found in the image (bounded by `ReaderOptions::maxNumberOfSymbols`,
   default 0xff — effectively unbounded for this corpus), the analogue of
   Java's `GenericMultipleBarcodeReader` used by `JavaZxingDecoder`/`c-zxing`.

## 5. Multi-Decode Output Convention

Some corpus images (`blackbox/multi-1`, `blackbox/multi-qrcode-1`, etc.)
contain more than one barcode. `c-zxing` Phase 5 (`c-zxing/FIDELITY.md`
§"Multi-barcode reader") settled on emitting **one TSV row per decoded
barcode** (not one row per image) so that multi-symbol images contribute
their full decode set to scoring rather than only the first hit. `cpp-zxing`
adopts the same convention: the eventual `Decode`/`main` stage (later tasks)
will iterate the `ZXing::Barcodes` vector returned by `ReadBarcodes` and emit
one output row per element, keyed the same way `c-zxing`'s equivalence test
keys results — `"{parent_dir}/{stem}"` — to avoid basename collisions between
e.g. `android-1/qrcode-1` and `android-2/qrcode-1`.

## 6. Luma Convention

Matching `c-zxing/image_loader.c`'s validated approach (which achieves
byte-parity with Java's `BufferedImageLuminanceSource` to within ±1 on
19/20 of the binarizer subset — see `c-zxing/FIDELITY.md` §"Binarizer
fidelity"): RGB → gray uses **rounded** ITU-R luma,
`round(0.299R + 0.587G + 0.114B)`, via the fixed-point coefficients
`round(c * 65536)` = 19595 / 38470 / 7471 — not stb_image's default
channel-reduction, which **truncates** and diverges from Java on ~47% of
pixels. Fully-transparent pixels (alpha == 0) are forced to white, matching
`BufferedImageLuminanceSource`'s constructor behavior. zxing-cpp exposes a
`RGBToLum` helper (`core/src/ImageView.h`) that later Corpus/ImageLoad tasks
should verify against this same rounding convention rather than assuming it
matches by default.

## 7. Format-Name Divergence Is Not a Scoring Hazard

`c-zxing/test_zxing_equivalence.py` scores two things: **hit/miss agreement**
(`found` vs `NOT_FOUND`/`LOAD_ERROR`, threshold 90%) and **decoded-text
match** (string equality on the payload, threshold 90%). It does **not**
compare the `format` field. This matters here because zxing-cpp renames two
formats relative to ZXing 3.5.2 (`RSS_14`→`DataBar`,
`RSS_EXPANDED`→`DataBarExpanded`; see §2) — a difference that would fail a
naive format-string diff but is invisible to the paper's actual scoring
methodology. `cpp-zxing`'s equivalence tests (later tasks) should follow the
same text+hit/miss convention, not format-string equality.

## 8. Claim Boundary

Per repo `CLAUDE.md`: this port preserves the DaCapo zxing *workload*
(decode the same corpus through an equivalent load → binarize → detect →
decode pipeline, at comparable allocation volume), not JVM object layout,
JIT behavior, or GC-specific runtime services. It is **not** a clean
isolation of GC cost, and per `docs/allocation-fidelity.md`, `zxing` is
currently classified **caveated-but-usable** (small size: exact/byte-digest
match; default size: workload-equivalent, not byte-identical — see
`c-zxing/FIDELITY.md`). This scaffold task (vendoring + build wiring + link
smoke test) makes no fidelity claim of its own; it only establishes that the
vendored `zxing-cpp` v2.3.0 read API links and resolves under this repo's
CMake tree. Output-equivalence and allocation-fidelity validation are the
job of later tasks (Corpus, ImageLoad, Decode, equivalence tests,
`FIDELITY.md`), and `cpp-zxing` does not qualify as a paper-facing
GC-vs-malloc case until that validation is documented, mirroring `c-zxing`'s
own staged validation history.

## 9. This Task's Scope (Scaffold)

- Vendored `zxing-cpp` as a nested git submodule at
  `cpp-zxing/vendor/zxing-cpp`, pinned to tag **`v2.3.0`**
  (commit `d6068bcebeb8fd9f0d35a99b00d202be86a14dbe`).
- `cpp-zxing/CMakeLists.txt` builds the vendored library **readers-only**
  (`ZXING_WRITERS=OFF`, `ZXING_EXAMPLES=OFF`, `ZXING_C_API=OFF`,
  `ZXING_UNIT_TESTS=OFF`), `EXCLUDE_FROM_ALL` so it is not built as part of
  the default `all` target unless something in this subdir depends on it.
- `cpp-zxing/test_link_main.cpp` proves the `ZXing::ZXing` target links and
  its read API (`ImageView`, `ReaderOptions::setTryHarder`/`setFormats`,
  `BarcodeFormat::Any`, `ImageFormat::Lum`, `ReadBarcodes`) resolves, by
  decoding a blank 4x4 image and asserting zero barcodes are found.
- **API-identifier correction found during Step 5 (build/verify):** the
  brief's smoke test used `#include "ZXing/ReadBarcode.h"` /
  `"ZXing/ReaderOptions.h"`. Those paths only exist **after** `make install`
  (`core/CMakeLists.txt` installs `PUBLIC_HEADER` to
  `${CMAKE_INSTALL_INCLUDEDIR}/ZXing`); with the vendored library consumed
  via `add_subdirectory(... EXCLUDE_FROM_ALL)` (no install step), the
  `ZXing::ZXing` target's build-interface include directory is
  `core/src` directly (`target_include_directories(ZXing PUBLIC
  $<BUILD_INTERFACE:.../core/src> ...)`), so headers resolve as bare
  filenames — exactly how zxing-cpp's own `example/ZXingReader.cpp` and the
  `wrappers/python`/`wrappers/wasm`/`wrappers/winrt`/`wrappers/android`
  sources include them (`#include "ReadBarcode.h"`). Corrected
  `test_link_main.cpp` to `#include "ReadBarcode.h"` /
  `#include "ReaderOptions.h"` (no `ZXing/` prefix). All four API
  identifiers named in the brief (`ImageFormat::Lum`,
  `ReaderOptions::setTryHarder`, `setFormats`, `BarcodeFormat::Any`,
  `ReadBarcodes`) resolved unchanged at v2.3.0 — only the include *path*
  needed correcting, not the identifiers themselves. Later tasks should use
  the same bare-filename include convention.

---

**References:**
- `c-zxing/JavaZxingDecoder.java` — Java golden-reference generator.
- `c-zxing/test_zxing_equivalence.py` — scoring methodology (hit/miss +
  text match, thresholds).
- `c-zxing/FIDELITY.md` — validated fidelity history this port must match or
  exceed before being paper-facing.
- `c-zxing/image_loader.c` — validated luma-conversion reference.
- `cpp-zxing/vendor/zxing-cpp/core/src/ReadBarcode.h`,
  `ReaderOptions.h`, `BarcodeFormat.h`, `ImageView.h` — vendored API surface
  (tag `v2.3.0`, commit `d6068bcebeb8fd9f0d35a99b00d202be86a14dbe`).
