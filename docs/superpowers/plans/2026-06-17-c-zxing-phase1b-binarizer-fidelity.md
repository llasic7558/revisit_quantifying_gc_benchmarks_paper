# c-zxing Phase 1b: HybridBinarizer Fidelity Gate Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Prove (and if needed, fix) that C's `binarizer.c` produces the same `BitMatrix` as Java's `com.google.zxing.common.HybridBinarizer` on a representative image subset, *before* any decoder is ported on top of it.

**Architecture:** The whole 2D pipeline consumes the BitMatrix from `hybrid_binarize()`. If that diverges from Java, every downstream decoder inherits the error and Phase 2–5 work is built on sand. This phase adds a Java reference dumper and a C dump mode, compares them byte-for-byte on a curated subset, and gates all decoder work on a clean match. This was Phase 6b in the original spec; the 2026-06-17 revision moved it to the front (decision D3).

**Tech Stack:** C11, Java 21 + ZXing 3.5.2 jar, Python 3 for the comparison harness.

Spec: `docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md` (Revision 2026-06-17, Phase 1b). Reference: zxing-cpp `HybridBinarizer` permitted as a *structural* guide only (decision D2); Java 3.5.2 is the behavioral truth.

---

### Task 1: Build the Java HybridBinarizer reference dumper

Emit Java's exact BitMatrix as a portable text format: width, height, then one line per row of `0`/`1`.

**Files:**
- Create: `c-zxing/tools/DumpBinarizer.java`
- Reference: ZXing `HybridBinarizer.getBlackMatrix()`, `BinaryBitmap`, `BufferedImageLuminanceSource`

- [ ] **Step 1: Write the dumper**

Create `c-zxing/tools/DumpBinarizer.java`:
```java
import com.google.zxing.*;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.common.BitMatrix;
import com.google.zxing.client.j2se.BufferedImageLuminanceSource;
import javax.imageio.ImageIO;
import java.awt.image.BufferedImage;
import java.io.*;
import java.nio.file.*;

public class DumpBinarizer {
  public static void main(String[] a) throws Exception {
    // args: <image-path> <out-txt>
    BufferedImage img = ImageIO.read(new File(a[0]));
    LuminanceSource src = new BufferedImageLuminanceSource(img);
    BinaryBitmap bb = new BinaryBitmap(new HybridBinarizer(src));
    BitMatrix m = bb.getBlackMatrix();
    try (BufferedWriter w = Files.newBufferedWriter(Paths.get(a[1]))) {
      w.write(m.getWidth() + " " + m.getHeight() + "\n");
      for (int y = 0; y < m.getHeight(); y++) {
        StringBuilder sb = new StringBuilder(m.getWidth());
        for (int x = 0; x < m.getWidth(); x++) sb.append(m.get(x, y) ? '1' : '0');
        w.write(sb.toString()); w.write("\n");
      }
    }
  }
}
```

- [ ] **Step 2: Compile it**

Run:
```bash
cd benchmarks/c-zxing
ZJAR=../dacapo-23.11-MR2-chopin/jar/zxing/javase-3.5.2-jar-with-dependencies.jar
javac -cp "$ZJAR" tools/DumpBinarizer.java -d tools/
```
Expected: compiles, produces `tools/DumpBinarizer.class`.

- [ ] **Step 3: Commit**

```bash
git add c-zxing/tools/DumpBinarizer.java
git commit -m "test(zxing): Java HybridBinarizer reference dumper"
```

---

### Task 2: Pick the curated subset and generate the Java reference dumps

**Files:**
- Create: `c-zxing/tools/binarizer_subset.txt` (list of ≥20 image paths)
- Create: `c-zxing/golden/binarizer/<dir>__<stem>.txt` (Java dumps)

- [ ] **Step 1: Choose a spanning subset**

Create `c-zxing/tools/binarizer_subset.txt` with ≥20 relative paths spanning conditions — clean/blurry, light/dark, 1D/2D, plus a couple of `falsepositives*` images. Seed it:
```
benchmark/android-1/qrcode-1.jpg
benchmark/android-2/code128-1.png
benchmark/android-2/pdf417-1.png
benchmark/android-2/datamatrix-1.png
blackbox/qrcode-1/1.png
blackbox/qrcode-4/1.png
blackbox/code128-1/1.png
blackbox/ean13-1/1.png
blackbox/upca-1/1.png
blackbox/pdf417-1/1.png
blackbox/datamatrix-1/1.png
blackbox/aztec-1/abc-37x37.png
blackbox/maxicode-1/1.png
blackbox/itf-1/1.png
blackbox/codabar-1/1.png
falsepositives-1/1.png
falsepositives-2/1.png
blackbox/qrcode-6/1.png
blackbox/code39-1/1.png
blackbox/rssexpandedstacked-1/1.png
```
Verify each path exists; replace any missing with a sibling that does:
```bash
cd benchmarks/c-zxing
D=../dacapo-23.11-MR2-chopin/dat/zxing
while read p; do [ -f "$D/$p" ] || echo "MISSING: $p"; done < tools/binarizer_subset.txt
```
Expected: no `MISSING` lines.

- [ ] **Step 2: Generate Java dumps**

Run:
```bash
cd benchmarks/c-zxing
ZJAR=../dacapo-23.11-MR2-chopin/jar/zxing/javase-3.5.2-jar-with-dependencies.jar
D=../dacapo-23.11-MR2-chopin/dat/zxing
mkdir -p golden/binarizer
while read p; do
  key=$(echo "$p" | tr '/' '_')
  java -Dfile.encoding=UTF-8 -cp "$ZJAR:tools" DumpBinarizer "$D/$p" "golden/binarizer/$key.txt"
done < tools/binarizer_subset.txt
ls golden/binarizer | wc -l
```
Expected: count == number of subset lines.

- [ ] **Step 3: Commit the frozen reference**

```bash
git add c-zxing/tools/binarizer_subset.txt c-zxing/golden/binarizer/
git commit -m "test(zxing): freeze Java HybridBinarizer dumps for fidelity subset"
```

---

### Task 3: Add a C BitMatrix dump mode

Add a `--dump-binarizer <img> <out>` CLI path to the C binary that runs `hybrid_binarize()` and writes the same `W H` + rows-of-`0`/`1` format.

**Files:**
- Modify: `c-zxing/zxing.c` (arg parse + early dump-and-exit branch)
- Inspect: `c-zxing/binarizer.c` (`hybrid_binarize`), `c-zxing/bit_matrix.c` (`bm_get`, width/height accessors in `zxing.h`)

- [ ] **Step 1: Add the dump branch to main()**

In `c-zxing/zxing.c`, in the arg loop add:
```c
        else if (strcmp(argv[i], "--dump-binarizer") == 0 && i + 2 < argc) {
            const char *img = argv[++i];
            const char *out = argv[++i];
            LuminanceSource *src = image_load(img);
            if (!src) { fprintf(stderr, "load failed: %s\n", img); return 1; }
            BitMatrix *m = hybrid_binarize(src);
            image_free(src);
            if (!m) { fprintf(stderr, "binarize failed\n"); return 1; }
            FILE *f = fopen(out, "wb");
            if (!f) { perror(out); return 1; }
            int W = m->width, H = m->height;   /* BitMatrix exposes public width/height fields */
            fprintf(f, "%d %d\n", W, H);
            for (int y = 0; y < H; y++) {
                for (int x = 0; x < W; x++) fputc(bm_get(m, x, y) ? '1' : '0', f);
                fputc('\n', f);
            }
            fclose(f); bm_free(m);
            return 0;
        }
```
(`bm_get` is a function; `width`/`height` are public struct fields — confirmed in `zxing.h`. If a future refactor adds accessors, grep `bm_get\b` to confirm.)

- [ ] **Step 2: Build**

Run: `make -C benchmarks/c-zxing`
Expected: builds clean.

- [ ] **Step 3: Smoke-test the dump format**

Run:
```bash
cd benchmarks/c-zxing
D=../dacapo-23.11-MR2-chopin/dat/zxing
./zxing --dump-binarizer "$D/benchmark/android-1/qrcode-1.jpg" /tmp/c_bin.txt
head -1 /tmp/c_bin.txt   # "W H"
head -1 golden/binarizer/benchmark_android-1_qrcode-1.jpg.txt
```
Expected: both first lines show the same `W H` dimensions.

- [ ] **Step 4: Commit**

```bash
git add c-zxing/zxing.c
git commit -m "feat(zxing): --dump-binarizer mode for fidelity comparison"
```

---

### Task 4: Build the comparison harness and run the gate

**Files:**
- Create: `c-zxing/tools/compare_binarizer.py`

- [ ] **Step 1: Write the comparison harness**

Create `c-zxing/tools/compare_binarizer.py`:
```python
#!/usr/bin/env python3
"""Compare C --dump-binarizer output against frozen Java dumps.

Exit 0 only if every subset image's BitMatrix is byte-identical, else report
per-image first-divergence (dimensions or first mismatching cell) and exit 1.
"""
import subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DATA = ROOT.parent / "dacapo-23.11-MR2-chopin" / "dat" / "zxing"
GOLD = ROOT / "golden" / "binarizer"
ZBIN = ROOT / "zxing"

def load(p: Path):
    lines = p.read_text().splitlines()
    w, h = map(int, lines[0].split())
    return w, h, lines[1:1 + h]

def main():
    subset = (HERE / "binarizer_subset.txt").read_text().split()
    fails = 0
    for rel in subset:
        key = rel.replace("/", "_")
        gold = GOLD / f"{key}.txt"
        out = Path(f"/tmp/cbin_{key}.txt")
        subprocess.run([str(ZBIN), "--dump-binarizer", str(DATA / rel), str(out)],
                       check=True)
        gw, gh, grows = load(gold)
        cw, ch, crows = load(out)
        if (gw, gh) != (cw, ch):
            print(f"DIM  {rel}: java={gw}x{gh} c={cw}x{ch}"); fails += 1; continue
        bad = next((y for y in range(gh) if grows[y] != crows[y]), None)
        if bad is not None:
            col = next(x for x in range(gw) if grows[bad][x] != crows[bad][x])
            print(f"CELL {rel}: first diff at ({col},{bad}) java={grows[bad][col]} c={crows[bad][col]}")
            fails += 1
    print(f"\n{len(subset)-fails}/{len(subset)} images byte-identical", file=sys.stderr)
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 2: Run the gate (the failing test)**

Run:
```bash
cd benchmarks/c-zxing
make
python3 tools/compare_binarizer.py
echo "exit=$?"
```
Expected: either all identical (`exit=0` — binarizer is faithful, skip Task 5) or a list of `DIM`/`CELL` divergences (`exit=1` — Task 5 fixes them).

- [ ] **Step 3: Commit the harness**

```bash
git add c-zxing/tools/compare_binarizer.py
git commit -m "test(zxing): binarizer byte-fidelity comparison harness"
```

---

### Task 5: Fix any binarizer divergence (conditional — only if Task 4 failed)

Skip entirely if Task 4 reported all identical.

**Files:**
- Modify: `c-zxing/binarizer.c`
- Reference: ZXing `HybridBinarizer.java` (block size `8`, `BLOCK_SIZE_POWER=3`, `MINIMUM_DIMENSION=40`, `MIN_DYNAMIC_RANGE=24`), `GlobalHistogramBinarizer` fallback for small images.

- [ ] **Step 1: Classify the divergence**

For the first failing image from Task 4, inspect whether it's (a) a dimension mismatch (image-load/luminance difference — check `image_loader.c` grayscale weights vs Java's `BufferedImageLuminanceSource`), or (b) a thresholding difference (block averaging, the `MIN_DYNAMIC_RANGE` smoothing, or the 2×2 neighbor-block average in `HybridBinarizer.calculateThresholdForBlock`).

- [ ] **Step 2: Align the specific constant/formula**

Port the exact arithmetic from `HybridBinarizer.java` for the divergent step. The most common divergences and their Java source-of-truth:
  - Luminance: Java `BufferedImageLuminanceSource` uses `(R+2G+B)/4`-style integer luma — match `image_loader.c` exactly.
  - Block average: `HybridBinarizer.calculateBlackPoints` sums `5x5`-ish blocks of `8x8` pixels; replicate the integer rounding.
  - Smoothing: when `max-min <= MIN_DYNAMIC_RANGE`, threshold falls back to `average/2` and the neighbor-average clamp `if (average < min/2)`.
  - Small-image fallback: if `width<MINIMUM_DIMENSION || height<MINIMUM_DIMENSION`, Java delegates to `GlobalHistogramBinarizer.getBlackMatrix`.

- [ ] **Step 3: Re-run the gate**

Run: `make -C benchmarks/c-zxing && python3 benchmarks/c-zxing/tools/compare_binarizer.py; echo exit=$?`
Expected: `exit=0`. Iterate Steps 1–3 per remaining divergence.

- [ ] **Step 4: Confirm no decode regression**

Run: `make -C benchmarks/c-zxing test-fidelity 2>&1 | tail -8`
Expected: small mismatches still 1; default mismatches ≤ recorded baseline (a binarizer fix may *reduce* default mismatches — record the new number).

- [ ] **Step 5: Commit**

```bash
git add c-zxing/binarizer.c c-zxing/image_loader.c
git commit -m "fix(zxing): align HybridBinarizer with Java 3.5.2 (binarizer fidelity gate)"
```

---

### Task 6: Wire the gate into the build and record exit

**Files:**
- Modify: `c-zxing/Makefile` (add `test-binarizer` target)
- Modify: `c-zxing/FIDELITY.md`

- [ ] **Step 1: Add a make target**

In `c-zxing/Makefile` add under `.PHONY`:
```make
test-binarizer: $(TARGET)
	@python3 tools/compare_binarizer.py
```
(append `test-binarizer` to the `.PHONY:` line).

- [ ] **Step 2: Run it via make**

Run: `make -C benchmarks/c-zxing test-binarizer`
Expected: `20/20 images byte-identical` (or the subset size), exit 0.

- [ ] **Step 3: Record the gate in FIDELITY.md and commit**

Add to `c-zxing/FIDELITY.md`:
```markdown
## Binarizer fidelity (Phase 1b, 2026-06-17)
C `hybrid_binarize()` is byte-identical to Java `HybridBinarizer` on the
`tools/binarizer_subset.txt` set (N images). Verified by `make test-binarizer`.
This gates all decoder ports (Phases 2–5).
```
```bash
git add c-zxing/Makefile c-zxing/FIDELITY.md
git commit -m "test(zxing): test-binarizer target + Phase 1b exit record"
```

---

## Phase 1b Exit Criteria

- `make test-binarizer` passes: C BitMatrix byte-identical to Java on the curated subset.
- `make test-fidelity` shows no default-mismatch regression vs baseline.
- **No decoder phase (2–5) starts until this passes.**
