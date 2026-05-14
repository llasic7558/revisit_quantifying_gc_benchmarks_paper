# c-zxing Default Parity — Phase 0 (Validation Infrastructure) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the validation harness that gates every later phase of c-zxing default parity work: a Java oracle generator, a per-image diff tool, a DaCapo digest checker, and an `--emit-oracle-tsv` mode in the C binary. Freeze golden oracles for both `-s small` and `-s default`, record the current-C baseline, and expose everything via `make test-fidelity`.

**Architecture:** One new Java tool (`tools/gen_java_oracle.java`) produces the ground-truth TSV. Two scripts (`tools/validate_per_image.py`, `tools/verify_digest.sh`) check C output against it. The C binary gains a single new flag `--emit-oracle-tsv <path>` that writes the same TSV format for diffable comparison. All tools follow the same 4-column TSV schema defined in Task 1.

**Tech Stack:** Java 11+ (ZXing javase 3.5.2 bundled in DaCapo jar), Python 3 + pytest (harness scripts, following `test_zxing_equivalence.py` patterns), C11 (existing), GNU Make, Bash.

**Spec reference:** `docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md` — this plan implements that spec's Phase 0.

**Working directory:** `/Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/c-zxing`. All file paths below are either absolute or relative to that directory unless noted.

---

## File structure

**New files (all created by this plan):**

| Path | Responsibility |
|---|---|
| `c-zxing/tools/gen_java_oracle.java` | Java reference runner; produces golden TSV by invoking ZXing's single-reader + multi-reader paths on each image |
| `c-zxing/tools/validate_per_image.py` | Python diff tool; reads Java oracle TSV + C output TSV, categorizes mismatches, exits non-zero on any mismatch |
| `c-zxing/tools/verify_digest.sh` | Bash script; runs C binary, computes DaCapo text-digest via `FileDigest`, compares to expected |
| `c-zxing/tools/README.md` | Usage doc for all three tools |
| `c-zxing/tools/test_oracle_format.py` | Pytest tests for TSV schema + validate_per_image.py logic |
| `c-zxing/golden/small-oracle.tsv` | Frozen Java ground truth for `-s small` (22 images, generated in Task 5) |
| `c-zxing/golden/default-oracle.tsv` | Frozen Java ground truth for `-s default` (1254 images, generated in Task 6) |
| `c-zxing/golden/baseline-report-phase0.md` | Baseline C mismatch numbers captured at end of phase (Task 11) |

**Modified files:**

| Path | Change |
|---|---|
| `c-zxing/zxing.c` | Add `--emit-oracle-tsv <path>` CLI flag that writes TSV rows per image (Task 8) |
| `c-zxing/Makefile` | Add `test-fidelity` phony target (Task 12) |
| `c-zxing/.gitignore` | Ignore compiled `gen_java_oracle.class` (Task 2 if needed) |

**Oracle TSV format (defined in Task 1, used by every other task):**

```
path<TAB>status<TAB>format<TAB>text
```

- `path`: path relative to DaCapo root `dacapo-23.11-MR2-chopin/dat/zxing/`, e.g. `benchmark/android-1/barcode-64.png`
- `status`: literal `"decoded"` or `"not_found"`
- `format`: ZXing `BarcodeFormat` name (`QR_CODE`, `UPC_A`, …) when `status=decoded`; empty string otherwise
- `text`: UTF-8 decoded barcode text when `status=decoded`; empty string otherwise. `\t`, `\n`, `\r` inside text are escaped as `\\t`, `\\n`, `\\r`.
- Multi-barcode images: one row per decoded barcode, all sharing the same `path`, sorted by `(format, text)` lexicographically.
- `not_found`: exactly one row per not-decoded image.
- First line is the literal header: `path\tstatus\tformat\ttext\n`.
- LF line endings only (byte `0x0A`). No CRLF.
- All paths and rows sorted lexicographically by UTF-8 byte order (stable across runs).

---

## Task 1: Oracle TSV schema + parser

**Files:**
- Create: `c-zxing/tools/test_oracle_format.py`
- Create (skeleton, content in Task 9): `c-zxing/tools/validate_per_image.py`

This task defines the TSV format in code via a parser + tests. Later tasks depend on this schema.

- [ ] **Step 1: Create a pytest config stub so tests can run from `c-zxing/tools/`**

  Create `c-zxing/tools/conftest.py`:

  ```python
  """Makes tools/ importable as a pytest-discovered directory."""
  ```

  (Empty module comment is sufficient — pytest auto-discovers.)

- [ ] **Step 2: Write the failing test for TSV parsing**

  Create `c-zxing/tools/test_oracle_format.py`:

  ```python
  """Tests for oracle TSV schema parsing."""
  from pathlib import Path
  import tempfile, textwrap
  import pytest

  from validate_per_image import parse_oracle_tsv, OracleRow


  def _write(contents: str) -> Path:
      f = tempfile.NamedTemporaryFile("w", suffix=".tsv", delete=False, encoding="utf-8")
      f.write(contents)
      f.close()
      return Path(f.name)


  def test_parses_header_only():
      path = _write("path\tstatus\tformat\ttext\n")
      rows = list(parse_oracle_tsv(path))
      assert rows == []


  def test_parses_single_decoded_row():
      path = _write(
          "path\tstatus\tformat\ttext\n"
          "benchmark/android-1/foo.png\tdecoded\tQR_CODE\thttp://example.com\n"
      )
      rows = list(parse_oracle_tsv(path))
      assert rows == [
          OracleRow("benchmark/android-1/foo.png", "decoded", "QR_CODE", "http://example.com")
      ]


  def test_parses_not_found_row():
      path = _write(
          "path\tstatus\tformat\ttext\n"
          "blackbox/falsepositives/01.png\tnot_found\t\t\n"
      )
      rows = list(parse_oracle_tsv(path))
      assert rows == [OracleRow("blackbox/falsepositives/01.png", "not_found", "", "")]


  def test_parses_multi_barcode_rows_shared_path():
      path = _write(
          "path\tstatus\tformat\ttext\n"
          "blackbox/multi-1/img.png\tdecoded\tEAN_13\t0001\n"
          "blackbox/multi-1/img.png\tdecoded\tQR_CODE\thello\n"
      )
      rows = list(parse_oracle_tsv(path))
      assert len(rows) == 2
      assert [r.path for r in rows] == ["blackbox/multi-1/img.png"] * 2
      assert [r.format for r in rows] == ["EAN_13", "QR_CODE"]


  def test_unescapes_tab_newline_cr_in_text():
      path = _write(
          "path\tstatus\tformat\ttext\n"
          "x.png\tdecoded\tQR_CODE\tline1\\nline2\\there\\rend\n"
      )
      [row] = list(parse_oracle_tsv(path))
      assert row.text == "line1\nline2\there\rend"


  def test_rejects_unknown_status():
      path = _write(
          "path\tstatus\tformat\ttext\n"
          "x.png\tmaybe\tQR_CODE\t\n"
      )
      with pytest.raises(ValueError, match="unknown status"):
          list(parse_oracle_tsv(path))


  def test_rejects_missing_header():
      path = _write("x.png\tdecoded\tQR_CODE\tfoo\n")
      with pytest.raises(ValueError, match="missing header"):
          list(parse_oracle_tsv(path))
  ```

- [ ] **Step 3: Run the failing test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v
  ```

  Expected: FAIL with `ModuleNotFoundError: No module named 'validate_per_image'`.

- [ ] **Step 4: Create the parser skeleton**

  Create `c-zxing/tools/validate_per_image.py`:

  ```python
  """Per-image diff between Java oracle TSV and C output TSV.

  Exit 0 only if C's outcomes are exactly equal to Java's on every image.
  """
  from __future__ import annotations

  from dataclasses import dataclass
  from pathlib import Path
  from typing import Iterable, Iterator


  @dataclass(frozen=True)
  class OracleRow:
      path: str
      status: str
      format: str
      text: str


  _VALID_STATUSES = {"decoded", "not_found"}


  def _unescape(s: str) -> str:
      out = []
      i = 0
      while i < len(s):
          c = s[i]
          if c == "\\" and i + 1 < len(s):
              nxt = s[i + 1]
              if nxt == "n":
                  out.append("\n"); i += 2; continue
              if nxt == "t":
                  out.append("\t"); i += 2; continue
              if nxt == "r":
                  out.append("\r"); i += 2; continue
              if nxt == "\\":
                  out.append("\\"); i += 2; continue
          out.append(c)
          i += 1
      return "".join(out)


  def parse_oracle_tsv(path: Path) -> Iterator[OracleRow]:
      """Yield OracleRow objects from a TSV file. Raises on schema violations."""
      with open(path, "r", encoding="utf-8", newline="") as f:
          first = f.readline()
          if first.rstrip("\n") != "path\tstatus\tformat\ttext":
              raise ValueError(f"{path}: missing header 'path\\tstatus\\tformat\\ttext'")
          for line_no, raw in enumerate(f, start=2):
              if not raw.endswith("\n"):
                  raise ValueError(f"{path}:{line_no}: line must end with LF")
              line = raw[:-1]
              parts = line.split("\t")
              if len(parts) != 4:
                  raise ValueError(
                      f"{path}:{line_no}: expected 4 tab-separated fields, got {len(parts)}"
                  )
              p, status, fmt, text = parts
              if status not in _VALID_STATUSES:
                  raise ValueError(f"{path}:{line_no}: unknown status '{status}'")
              yield OracleRow(p, status, fmt, _unescape(text))
  ```

- [ ] **Step 5: Run the tests to verify they pass**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v
  ```

  Expected: 7 passed.

- [ ] **Step 6: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/conftest.py c-zxing/tools/test_oracle_format.py c-zxing/tools/validate_per_image.py
  git commit -m "phase0: define oracle TSV schema and parser"
  ```

---

## Task 2: Java oracle generator (file walking only, no decoding)

**Files:**
- Create: `c-zxing/tools/gen_java_oracle.java`

Start with just file iteration + header emission; decoding logic comes in Task 3.

- [ ] **Step 1: Write the tool-level test (skeleton) that runs Java oracle and checks header-only output**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  import subprocess, shutil

  SCRIPT_DIR = Path(__file__).parent
  ZXING_DIR = SCRIPT_DIR.parent
  DACAPO = ZXING_DIR.parent / "dacapo-23.11-MR2-chopin"
  ZXING_JAR = DACAPO / "jar" / "zxing" / "javase-3.5.2-jar-with-dependencies.jar"


  def _compile_java_oracle(tmp_dir: Path) -> Path:
      """Compile gen_java_oracle.java into tmp_dir, return class directory."""
      src = SCRIPT_DIR / "gen_java_oracle.java"
      subprocess.run(
          ["javac", "-cp", str(ZXING_JAR), "-d", str(tmp_dir), str(src)],
          check=True, capture_output=True, text=True,
      )
      return tmp_dir


  @pytest.mark.skipif(shutil.which("javac") is None, reason="javac not installed")
  def test_oracle_generator_emits_header_for_empty_dir(tmp_path):
      classes = _compile_java_oracle(tmp_path / "classes")
      empty = tmp_path / "empty"
      empty.mkdir()
      out = tmp_path / "out.tsv"
      subprocess.run(
          ["java", "-Dfile.encoding=UTF-8", "-Duser.language=en", "-Duser.country=US",
           "-cp", f"{ZXING_JAR}:{classes}",
           "GenJavaOracle", str(empty), str(out), str(empty)],
          check=True, capture_output=True, text=True,
      )
      assert out.read_text(encoding="utf-8") == "path\tstatus\tformat\ttext\n"
  ```

- [ ] **Step 2: Run to verify failure**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_oracle_generator_emits_header_for_empty_dir -v
  ```

  Expected: FAIL (file `gen_java_oracle.java` does not exist).

- [ ] **Step 3: Create the skeleton Java oracle generator**

  Create `c-zxing/tools/gen_java_oracle.java`:

  ```java
  import java.io.*;
  import java.nio.file.*;
  import java.util.*;

  /**
   * Produces the ground-truth TSV for c-zxing validation.
   *
   * Usage:
   *   java -Dfile.encoding=UTF-8 GenJavaOracle <corpus-dir> <output-tsv> <relativize-root>
   *
   * <relativize-root> is the directory that output paths are relativized against
   * (typically the DaCapo zxing data root).
   *
   * TSV format (LF line endings, UTF-8):
   *   path<TAB>status<TAB>format<TAB>text
   * where status is "decoded" or "not_found"; format and text are empty when
   * status=not_found. Multi-barcode images emit multiple rows sharing `path`,
   * sorted by (format, text). See spec 2026-04-16-c-zxing-default-parity-design.md.
   */
  public final class GenJavaOracle {

      public static void main(String[] args) throws Exception {
          if (args.length != 3) {
              System.err.println("Usage: GenJavaOracle <corpus-dir> <output-tsv> <relativize-root>");
              System.exit(2);
          }
          Path corpus = Paths.get(args[0]).toAbsolutePath().normalize();
          Path outTsv = Paths.get(args[1]).toAbsolutePath().normalize();
          Path relRoot = Paths.get(args[2]).toAbsolutePath().normalize();

          List<Path> files = new ArrayList<>();
          if (Files.isDirectory(corpus)) {
              try (var stream = Files.walk(corpus)) {
                  stream.filter(Files::isRegularFile)
                        .filter(GenJavaOracle::isImage)
                        .sorted()
                        .forEach(files::add);
              }
          }

          try (Writer w = new OutputStreamWriter(
                  new BufferedOutputStream(new FileOutputStream(outTsv.toFile())),
                  java.nio.charset.StandardCharsets.UTF_8)) {
              w.write("path\tstatus\tformat\ttext\n");
              for (Path file : files) {
                  String rel = relRoot.relativize(file).toString().replace(File.separatorChar, '/');
                  // Decoding logic added in Task 3. For now: skip all files.
                  // (This path is taken only by the empty-dir test.)
                  w.write(rel); w.write("\tnot_found\t\t\n");
              }
          }
      }

      private static boolean isImage(Path p) {
          String n = p.getFileName().toString().toLowerCase(Locale.ROOT);
          return n.endsWith(".jpg") || n.endsWith(".jpeg") || n.endsWith(".png")
              || n.endsWith(".gif") || n.endsWith(".bmp");
      }
  }
  ```

- [ ] **Step 4: Run the header-only test to verify it passes**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_oracle_generator_emits_header_for_empty_dir -v
  ```

  Expected: 1 passed.

- [ ] **Step 5: Add gen_java_oracle compiled classes to .gitignore**

  Append to `c-zxing/.gitignore` (create if absent):

  ```
  tools/*.class
  tools/__pycache__/
  ```

- [ ] **Step 6: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/gen_java_oracle.java c-zxing/tools/test_oracle_format.py c-zxing/.gitignore
  git commit -m "phase0: java oracle generator skeleton (walks files, emits header)"
  ```

---

## Task 3: Java oracle generator — single-barcode decoding

**Files:**
- Modify: `c-zxing/tools/gen_java_oracle.java` (replace Task 2's `not_found`-for-all stub with real `MultiFormatReader` logic)
- Modify: `c-zxing/tools/test_oracle_format.py` (add decoding test on fixed images)

- [ ] **Step 1: Add a test that decodes a known QR image and checks the output row**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  BENCHMARK_DIR = DACAPO / "dat" / "zxing" / "benchmark"
  QRCODE_BLACKBOX = DACAPO / "dat" / "zxing" / "blackbox" / "qrcode-1"


  @pytest.mark.skipif(not BENCHMARK_DIR.exists(), reason="DaCapo zxing data not present")
  def test_oracle_generator_decodes_a_known_qr_image(tmp_path):
      classes = _compile_java_oracle(tmp_path / "classes")
      out = tmp_path / "out.tsv"
      subprocess.run(
          ["java", "-Dfile.encoding=UTF-8", "-Duser.language=en", "-Duser.country=US",
           "-cp", f"{ZXING_JAR}:{classes}",
           "GenJavaOracle", str(QRCODE_BLACKBOX), str(out), str(DACAPO / "dat" / "zxing")],
          check=True, capture_output=True, text=True,
      )
      rows = list(parse_oracle_tsv(out))
      assert len(rows) > 0, "expected at least one row from qrcode-1 directory"
      decoded = [r for r in rows if r.status == "decoded"]
      assert len(decoded) >= 15, f"expected ≥15 decodes in qrcode-1, got {len(decoded)}"
      assert all(r.format == "QR_CODE" for r in decoded), \
          f"unexpected non-QR formats: {[r.format for r in decoded if r.format != 'QR_CODE']}"
  ```

- [ ] **Step 2: Run to verify failure**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_oracle_generator_decodes_a_known_qr_image -v
  ```

  Expected: FAIL (Task 2's stub emits `not_found` for all files).

- [ ] **Step 3: Replace the stub with real decoding logic**

  Replace the body of `main()` in `gen_java_oracle.java` (after the `files` population loop; keep the Writer `try` block structure) with:

  ```java
          // Build hints once.
          Map<com.google.zxing.DecodeHintType, Object> hints = new EnumMap<>(com.google.zxing.DecodeHintType.class);
          hints.put(com.google.zxing.DecodeHintType.TRY_HARDER, Boolean.TRUE);
          hints.put(com.google.zxing.DecodeHintType.POSSIBLE_FORMATS,
                    EnumSet.allOf(com.google.zxing.BarcodeFormat.class));

          try (Writer w = new OutputStreamWriter(
                  new BufferedOutputStream(new FileOutputStream(outTsv.toFile())),
                  java.nio.charset.StandardCharsets.UTF_8)) {
              w.write("path\tstatus\tformat\ttext\n");
              for (Path file : files) {
                  String rel = relRoot.relativize(file).toString().replace(File.separatorChar, '/');
                  List<String[]> rowsForFile = decodeOne(file, hints);
                  if (rowsForFile.isEmpty()) {
                      w.write(rel); w.write("\tnot_found\t\t\n");
                  } else {
                      rowsForFile.sort(Comparator.<String[], String>comparing(r -> r[0])
                                                 .thenComparing(r -> r[1]));
                      for (String[] r : rowsForFile) {
                          w.write(rel);
                          w.write("\tdecoded\t");
                          w.write(r[0]); // format
                          w.write("\t");
                          w.write(escape(r[1])); // text
                          w.write("\n");
                      }
                  }
              }
          }
      }

      /** Returns list of (format, text) pairs. Empty list ⇒ not_found. */
      private static List<String[]> decodeOne(
              Path file,
              Map<com.google.zxing.DecodeHintType, Object> hints) {
          try {
              var image = javax.imageio.ImageIO.read(file.toFile());
              if (image == null) return List.of(); // unreadable ⇒ treat as not_found
              var source = new com.google.zxing.client.j2se.BufferedImageLuminanceSource(image);
              var bitmap = new com.google.zxing.BinaryBitmap(new com.google.zxing.common.HybridBinarizer(source));
              var reader = new com.google.zxing.MultiFormatReader();
              com.google.zxing.Result result = reader.decode(bitmap, hints);
              return List.of(new String[]{ result.getBarcodeFormat().name(), result.getText() });
          } catch (com.google.zxing.NotFoundException e) {
              return List.of();
          } catch (Exception e) {
              // Any other exception (ChecksumException, FormatException) ⇒ treat as not_found
              // to match ZXing's CommandLineRunner behavior, which swallows these.
              return List.of();
          }
      }

      private static String escape(String s) {
          StringBuilder out = new StringBuilder(s.length());
          for (int i = 0; i < s.length(); i++) {
              char c = s.charAt(i);
              switch (c) {
                  case '\\': out.append("\\\\"); break;
                  case '\t': out.append("\\t"); break;
                  case '\n': out.append("\\n"); break;
                  case '\r': out.append("\\r"); break;
                  default:   out.append(c);
              }
          }
          return out.toString();
      }
  ```

  Ensure `decodeOne` and `escape` are new `private static` methods at class scope (alongside `isImage`).

- [ ] **Step 4: Run the decoding test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_oracle_generator_decodes_a_known_qr_image -v
  ```

  Expected: 1 passed.

- [ ] **Step 5: Run all tests together to ensure no regression**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v
  ```

  Expected: all pass.

- [ ] **Step 6: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/gen_java_oracle.java c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: java oracle generator emits decoded/not_found rows"
  ```

---

## Task 4: Java oracle generator — multi-barcode support

**Files:**
- Modify: `c-zxing/tools/gen_java_oracle.java` (switch to `GenericMultipleBarcodeReader`)
- Modify: `c-zxing/tools/test_oracle_format.py` (add multi-barcode test)

- [ ] **Step 1: Add a test for multi-barcode decoding**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  MULTI_QR_BLACKBOX = DACAPO / "dat" / "zxing" / "blackbox" / "multi-qrcode-1"


  @pytest.mark.skipif(not MULTI_QR_BLACKBOX.exists(), reason="multi-qrcode-1 data not present")
  def test_oracle_generator_emits_multiple_rows_for_multi_barcode_image(tmp_path):
      classes = _compile_java_oracle(tmp_path / "classes")
      out = tmp_path / "out.tsv"
      subprocess.run(
          ["java", "-Dfile.encoding=UTF-8", "-Duser.language=en", "-Duser.country=US",
           "-cp", f"{ZXING_JAR}:{classes}",
           "GenJavaOracle", str(MULTI_QR_BLACKBOX), str(out), str(DACAPO / "dat" / "zxing")],
          check=True, capture_output=True, text=True,
      )
      rows = list(parse_oracle_tsv(out))
      by_path = {}
      for r in rows:
          by_path.setdefault(r.path, []).append(r)
      # At least one image should yield >1 decoded rows (that's the point of multi-qrcode-1)
      multi = {p: rs for p, rs in by_path.items() if len(rs) > 1 and all(r.status == "decoded" for r in rs)}
      assert len(multi) >= 1, f"expected ≥1 multi-decode in multi-qrcode-1, got {by_path}"
      # Rows for a given path must be sorted by (format, text).
      for p, rs in multi.items():
          keys = [(r.format, r.text) for r in rs]
          assert keys == sorted(keys), f"{p}: rows not sorted by (format, text): {keys}"
  ```

- [ ] **Step 2: Run to verify failure**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_oracle_generator_emits_multiple_rows_for_multi_barcode_image -v
  ```

  Expected: FAIL (single-result decoder only emits 1 row per image).

- [ ] **Step 3: Replace `decodeOne` with multi-barcode-aware logic**

  In `gen_java_oracle.java`, replace the `decodeOne` method with:

  ```java
      /** Returns list of (format, text) pairs. Empty list ⇒ not_found. */
      private static List<String[]> decodeOne(
              Path file,
              Map<com.google.zxing.DecodeHintType, Object> hints) {
          try {
              var image = javax.imageio.ImageIO.read(file.toFile());
              if (image == null) return List.of();
              var source = new com.google.zxing.client.j2se.BufferedImageLuminanceSource(image);
              var bitmap = new com.google.zxing.BinaryBitmap(new com.google.zxing.common.HybridBinarizer(source));
              var single = new com.google.zxing.MultiFormatReader();
              var multi = new com.google.zxing.multi.GenericMultipleBarcodeReader(single);
              try {
                  com.google.zxing.Result[] results = multi.decodeMultiple(bitmap, hints);
                  if (results == null || results.length == 0) return List.of();
                  List<String[]> out = new ArrayList<>(results.length);
                  for (com.google.zxing.Result r : results) {
                      out.add(new String[]{ r.getBarcodeFormat().name(), r.getText() });
                  }
                  return out;
              } catch (com.google.zxing.NotFoundException e) {
                  return List.of();
              }
          } catch (com.google.zxing.NotFoundException e) {
              return List.of();
          } catch (Exception e) {
              return List.of();
          }
      }
  ```

  `GenericMultipleBarcodeReader.decodeMultiple` falls back to single-decode on images with only one barcode, so this replaces (not augments) the previous logic.

- [ ] **Step 4: Run the multi-barcode test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_oracle_generator_emits_multiple_rows_for_multi_barcode_image -v
  ```

  Expected: 1 passed.

- [ ] **Step 5: Run all tests**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v
  ```

  Expected: all pass (including the qr-code single-decode test still passing, because `GenericMultipleBarcodeReader` returns 1-element arrays for single-barcode images).

- [ ] **Step 6: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/gen_java_oracle.java c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: java oracle uses GenericMultipleBarcodeReader for multi-barcode images"
  ```

---

## Task 5: Generate and freeze `small-oracle.tsv`

**Files:**
- Create: `c-zxing/golden/small-oracle.tsv`
- Create: `c-zxing/tools/regen_oracle.sh` (helper for reproducibility)

- [ ] **Step 1: Write a helper script to generate an oracle TSV**

  Create `c-zxing/tools/regen_oracle.sh`:

  ```bash
  #!/usr/bin/env bash
  # Regenerate a golden oracle TSV. Idempotent; uses UTF-8 locale pinning.
  # Usage: tools/regen_oracle.sh <small|default>
  set -euo pipefail

  SIZE="${1:?usage: regen_oracle.sh <small|default>}"
  SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
  ZXING_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
  DACAPO="$(cd "$ZXING_DIR/../dacapo-23.11-MR2-chopin" && pwd)"
  ZXING_JAR="$DACAPO/jar/zxing/javase-3.5.2-jar-with-dependencies.jar"
  DATA_ROOT="$DACAPO/dat/zxing"

  case "$SIZE" in
      small)   CORPUS="$DATA_ROOT/benchmark" ;;
      default) CORPUS="$DATA_ROOT" ;;
      *) echo "unknown size: $SIZE (use small or default)" >&2; exit 2 ;;
  esac

  OUT="$ZXING_DIR/golden/$SIZE-oracle.tsv"
  CLASSES="$(mktemp -d)"
  trap 'rm -rf "$CLASSES"' EXIT

  javac -cp "$ZXING_JAR" -d "$CLASSES" "$SCRIPT_DIR/gen_java_oracle.java"

  mkdir -p "$ZXING_DIR/golden"
  java \
      -Dfile.encoding=UTF-8 \
      -Duser.language=en \
      -Duser.country=US \
      -cp "$ZXING_JAR:$CLASSES" \
      GenJavaOracle \
      "$CORPUS" \
      "$OUT" \
      "$DATA_ROOT"

  echo "Wrote $OUT ($(wc -l < "$OUT") lines)"
  ```

  Make executable:

  ```bash
  chmod +x c-zxing/tools/regen_oracle.sh
  ```

- [ ] **Step 2: Run regen_oracle.sh small**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  c-zxing/tools/regen_oracle.sh small
  ```

  Expected output: `Wrote .../golden/small-oracle.tsv (N lines)` where N ≥ 19 (1 header + 22 images, with at least 18 decoded rows since Java does 18/22 at `-s small`; multi-barcode images could push this up but there are none in the small corpus).

- [ ] **Step 3: Sanity-check the file**

  ```bash
  head -1 c-zxing/golden/small-oracle.tsv
  # → exactly: path<TAB>status<TAB>format<TAB>text

  grep -c $'\tdecoded\t' c-zxing/golden/small-oracle.tsv
  # → 18 (matches Java's 18/22 at -s small)

  grep -c $'\tnot_found\t\t$' c-zxing/golden/small-oracle.tsv
  # → 4
  ```

- [ ] **Step 4: Add a pytest that asserts the frozen oracle matches Java's decode count**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  SMALL_ORACLE = ZXING_DIR / "golden" / "small-oracle.tsv"


  @pytest.mark.skipif(not SMALL_ORACLE.exists(), reason="run tools/regen_oracle.sh small first")
  def test_small_oracle_has_18_decoded_rows():
      """Sanity-check: Java decodes exactly 18/22 at -s small; oracle must agree."""
      rows = list(parse_oracle_tsv(SMALL_ORACLE))
      decoded = [r for r in rows if r.status == "decoded"]
      not_found = [r for r in rows if r.status == "not_found"]
      assert len(decoded) == 18, f"expected 18 decoded rows, got {len(decoded)}"
      assert len(not_found) == 4, f"expected 4 not_found rows, got {len(not_found)}"
      # 22 unique paths total (small corpus = 22 images)
      paths = {r.path for r in rows}
      assert len(paths) == 22, f"expected 22 unique paths, got {len(paths)}"
  ```

- [ ] **Step 5: Run the test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_small_oracle_has_18_decoded_rows -v
  ```

  Expected: 1 passed.

- [ ] **Step 6: Commit the frozen oracle**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/golden/small-oracle.tsv c-zxing/tools/regen_oracle.sh c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: freeze small-oracle.tsv (Java 18/22 decodes) and regen helper"
  ```

---

## Task 6: Generate and freeze `default-oracle.tsv`

**Files:**
- Create: `c-zxing/golden/default-oracle.tsv`

- [ ] **Step 1: Run regen_oracle.sh default**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  time c-zxing/tools/regen_oracle.sh default
  ```

  Expected output: `Wrote .../golden/default-oracle.tsv (N lines)` where N is at least 964 (1 header + ≥963 decode rows + ≥291 not_found rows; more if multi-barcode images produce extra rows).

  Expected runtime: 1–3 minutes single-threaded on a modern CPU. If it takes >10 minutes, something is wrong (likely ImageIO stalling on a corrupt file) — check stderr.

- [ ] **Step 2: Sanity-check**

  ```bash
  head -1 c-zxing/golden/default-oracle.tsv
  # → exactly: path<TAB>status<TAB>format<TAB>text

  # Unique paths must equal 1254 (the default corpus size)
  awk -F'\t' 'NR > 1 {print $1}' c-zxing/golden/default-oracle.tsv | sort -u | wc -l
  # → 1254

  # Decoded-status rows must count at least 963 (one per decoded image; multi-barcode
  # images may add extra rows, so ≥ 963, not == 963)
  grep -c $'\tdecoded\t' c-zxing/golden/default-oracle.tsv
  # → ≥ 963
  ```

- [ ] **Step 3: Add a pytest asserting the default oracle matches Java's expected counts**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  DEFAULT_ORACLE = ZXING_DIR / "golden" / "default-oracle.tsv"


  @pytest.mark.skipif(not DEFAULT_ORACLE.exists(), reason="run tools/regen_oracle.sh default first")
  def test_default_oracle_covers_1254_images_and_963_decoded():
      """DaCapo -s default decodes exactly 963/1254. Oracle must agree on counts.

      Multi-barcode images may add extra rows beyond 1254 total; the invariants
      are:
        - unique paths == 1254
        - images with ≥1 decoded row == 963 (matching Java's success count)
      """
      rows = list(parse_oracle_tsv(DEFAULT_ORACLE))
      paths = {r.path for r in rows}
      assert len(paths) == 1254, f"expected 1254 unique paths, got {len(paths)}"

      decoded_paths = {r.path for r in rows if r.status == "decoded"}
      not_found_paths = {r.path for r in rows if r.status == "not_found"}

      assert len(decoded_paths) == 963, f"expected 963 decoded-image paths, got {len(decoded_paths)}"
      assert len(not_found_paths) == 291, f"expected 291 not_found paths, got {len(not_found_paths)}"
      # Sanity: every path is either in decoded or not_found, never both.
      assert decoded_paths.isdisjoint(not_found_paths)
  ```

- [ ] **Step 4: Run the test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_default_oracle_covers_1254_images_and_963_decoded -v
  ```

  Expected: 1 passed.

- [ ] **Step 5: Commit the frozen default oracle**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/golden/default-oracle.tsv c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: freeze default-oracle.tsv (Java 963/1254 decodes across 1254 images)"
  ```

---

## Task 7: Verify oracle determinism across re-runs

**Files:**
- Modify: `c-zxing/tools/test_oracle_format.py` (add determinism test)

- [ ] **Step 1: Add the determinism test**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  import hashlib


  def _sha256(p: Path) -> str:
      h = hashlib.sha256()
      with open(p, "rb") as f:
          for chunk in iter(lambda: f.read(65536), b""):
              h.update(chunk)
      return h.hexdigest()


  @pytest.mark.skipif(not SMALL_ORACLE.exists(), reason="regenerate small oracle first")
  def test_small_oracle_is_byte_deterministic_across_three_runs(tmp_path):
      """Regenerate small-oracle.tsv three times into tmp; all three must be
      byte-identical to each other and to the committed golden file."""
      import shutil
      baseline = _sha256(SMALL_ORACLE)
      regen_script = SCRIPT_DIR / "regen_oracle.sh"
      for i in range(3):
          staging_dir = tmp_path / f"run{i}"
          staging_dir.mkdir()
          # Copy the committed oracle aside, run regen, compare, restore.
          target = ZXING_DIR / "golden" / "small-oracle.tsv"
          backup = staging_dir / "backup.tsv"
          shutil.copy2(target, backup)
          try:
              subprocess.run(
                  ["bash", str(regen_script), "small"],
                  check=True, capture_output=True, text=True,
                  cwd=str(ZXING_DIR.parent),
              )
              new_hash = _sha256(target)
              assert new_hash == baseline, \
                  f"run {i}: regenerated small-oracle.tsv hash {new_hash} != baseline {baseline}"
          finally:
              shutil.copy2(backup, target)
  ```

- [ ] **Step 2: Run the determinism test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_small_oracle_is_byte_deterministic_across_three_runs -v
  ```

  Expected: 1 passed (takes ~20–40 seconds — 3 re-runs of javac+java on the small corpus).

  **If it fails**, the Java decoder is producing non-deterministic output. Investigate before proceeding: most likely cause is `HashMap` iteration order or `ImageIO` plugin ordering. Pin with `-Djava.util.HashMap.defaultRandomSeed=0` or switch to `LinkedHashMap`.

- [ ] **Step 3: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: verify small oracle is byte-deterministic across 3 regenerations"
  ```

---

## Task 8: Add `--emit-oracle-tsv <path>` to C zxing

**Files:**
- Modify: `c-zxing/zxing.c` (add CLI flag + emit path)
- Modify: `c-zxing/tools/test_oracle_format.py` (add C-side smoke test)

The C binary must emit a TSV in the same schema as the Java oracle so that `validate_per_image.py` can diff them. Multi-barcode support comes in Phase 5; for now, emit one row per image (decoded or not_found).

- [ ] **Step 1: Add the C-side smoke test**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  import os


  def _build_c_binary() -> Path:
      binary = ZXING_DIR / "zxing"
      subprocess.run(["make", "-C", str(ZXING_DIR)], check=True, capture_output=True, text=True)
      assert binary.exists(), "zxing binary was not built"
      return binary


  @pytest.mark.skipif(not BENCHMARK_DIR.exists(), reason="DaCapo data missing")
  def test_c_emit_oracle_tsv_produces_schema_compliant_output(tmp_path):
      binary = _build_c_binary()
      out = tmp_path / "c_small.tsv"
      subprocess.run(
          [str(binary), "-s", "small", "--emit-oracle-tsv", str(out)],
          check=True, capture_output=True, text=True,
      )
      assert out.exists(), "--emit-oracle-tsv did not write the file"
      rows = list(parse_oracle_tsv(out))  # will raise if schema is wrong
      # 22 unique paths in small corpus
      paths = {r.path for r in rows}
      assert len(paths) == 22, f"expected 22 unique paths, got {len(paths)}"
      # Every status must be decoded or not_found (parser already checks this;
      # this assertion guards against a regression that bypasses the parser).
      assert all(r.status in {"decoded", "not_found"} for r in rows)
  ```

- [ ] **Step 2: Run to verify failure**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_c_emit_oracle_tsv_produces_schema_compliant_output -v
  ```

  Expected: FAIL — either the binary rejects the unknown flag, or it silently ignores it and the output file is never created.

- [ ] **Step 3: Read `c-zxing/zxing.c` around the main()'s arg-parsing and decode_worker to understand where to hook in**

  ```bash
  cd c-zxing && awk '/^int main/,/^}/' zxing.c | head -80
  ```

  Note the existing flags: `-s`, `--input`, `-n`, `-t`, `--try-harder`, `--dump-results`, `--alloc-stats`, `--workload-stats`. We'll add `--emit-oracle-tsv` following the same pattern.

- [ ] **Step 4: Modify `c-zxing/zxing.c` — add the flag**

  In `main()`, after `const char *workload_stats_path = NULL;` (around line 141), add:

  ```c
      const char *oracle_tsv_path = NULL;
      const char *data_root = NULL;  /* for path relativization in oracle TSV */
  ```

  In the arg-parsing loop (right after the `--workload-stats` case), add:

  ```c
          else if (strcmp(argv[i], "--emit-oracle-tsv") == 0 && i + 1 < argc)
              oracle_tsv_path = argv[++i];
  ```

  After `input_dir` is resolved from `size`, set the relativization root. Right after the `size` preset block (after the closing `}` of `if (size)`), add:

  ```c
      if (size) {
          /* DaCapo data root is two levels up from the small corpus, one level up from default */
          if (strcmp(size, "small") == 0)
              data_root = "../dacapo-23.11-MR2-chopin/dat/zxing";
          else
              data_root = "../dacapo-23.11-MR2-chopin/dat/zxing";
      } else {
          data_root = input_dir;  /* for --input mode, no relativization needed beyond input_dir */
      }
  ```

- [ ] **Step 5: Modify `c-zxing/zxing.c` — emit TSV rows**

  Add a helper function above `main()`:

  ```c
  /* ── Oracle TSV emission ─────────────────────────────────────────── */

  /* Escape special characters for TSV text field: \t, \n, \r, \\ */
  static void write_escaped(FILE *f, const char *s) {
      for (const char *p = s; *p; p++) {
          switch (*p) {
              case '\\': fputs("\\\\", f); break;
              case '\t': fputs("\\t", f); break;
              case '\n': fputs("\\n", f); break;
              case '\r': fputs("\\r", f); break;
              default:   fputc((unsigned char)*p, f);
          }
      }
  }

  /* Return path relative to data_root (both absolute or both relative).
   * If path doesn't start with data_root, returns path unchanged. */
  static const char *relativize(const char *path, const char *data_root) {
      size_t rlen = strlen(data_root);
      if (rlen > 0 && strncmp(path, data_root, rlen) == 0) {
          const char *rest = path + rlen;
          if (*rest == '/') rest++;
          return rest;
      }
      return path;
  }
  ```

  Next, extend the decode loop. Because `decode_worker` is a `pthread_t` callback with no access to the TSV FILE*, and multi-threaded writes are non-deterministic, the TSV emission path must run **single-threaded** and collect results in order. The cleanest structural change:

  Replace the iteration block inside the `for (int iter…)` loop (lines ~191–209) with:

  ```c
          FILE *tsv = NULL;
          if (oracle_tsv_path) {
              tsv = fopen(oracle_tsv_path, "wb");
              if (!tsv) { perror(oracle_tsv_path); return 1; }
              fputs("path\tstatus\tformat\ttext\n", tsv);
              /* TSV mode forces single-threaded for deterministic output. */
              num_threads = 1;
          }

          if (oracle_tsv_path) {
              /* Single-threaded, emits one row per image directly. */
              for (int i = 0; i < files.count; i++) {
                  const char *path = files.paths[i];
                  atomic_fetch_add_explicit(&wl_images_processed, 1, memory_order_relaxed);
                  atomic_fetch_add_explicit(&wl_decode_attempts, 1, memory_order_relaxed);

                  LuminanceSource *src = image_load(path);
                  DecodeResult *r = NULL;
                  if (src) {
                      r = multi_format_decode(src, &hints);
                      image_free(src);
                  }

                  const char *rel = relativize(path, data_root);
                  if (r) {
                      atomic_fetch_add(&success_count, 1);
                      atomic_fetch_add_explicit(&wl_decode_successes, 1, memory_order_relaxed);
                      fputs(rel, tsv);
                      fputs("\tdecoded\t", tsv);
                      fputs(format_name(r->format), tsv);
                      fputc('\t', tsv);
                      write_escaped(tsv, r->text);
                      fputc('\n', tsv);
                      result_free(r);
                  } else {
                      fputs(rel, tsv);
                      fputs("\tnot_found\t\t\n", tsv);
                  }
              }
              fclose(tsv);
          } else if (num_threads <= 1) {
              decode_worker(&ctx);
          } else {
              pthread_t *threads = (pthread_t *)malloc(num_threads * sizeof(pthread_t));
              for (int t = 0; t < num_threads; t++)
                  pthread_create(&threads[t], NULL, decode_worker, &ctx);
              for (int t = 0; t < num_threads; t++)
                  pthread_join(threads[t], NULL);
              free(threads);
          }
  ```

  Also update `print_usage()` (around line 115) to document the new flag:

  ```c
          "  --emit-oracle-tsv <p> Emit per-image decode results as TSV (forces -t 1)\n"
  ```

- [ ] **Step 6: Rebuild and run the smoke test**

  ```bash
  make -C c-zxing clean && make -C c-zxing
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_c_emit_oracle_tsv_produces_schema_compliant_output -v
  ```

  Expected: 1 passed.

- [ ] **Step 7: Run all tests to confirm no regression**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v
  ```

  Expected: all pass.

- [ ] **Step 8: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/zxing.c c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: add --emit-oracle-tsv flag to c-zxing for per-image validation"
  ```

---

## Task 9: Complete `validate_per_image.py` (diff + categorization)

**Files:**
- Modify: `c-zxing/tools/validate_per_image.py` (add diff logic + CLI)
- Modify: `c-zxing/tools/test_oracle_format.py` (add diff tests)

The parser from Task 1 is the foundation; now add the diff logic that compares two TSVs and reports mismatches by category.

- [ ] **Step 1: Add diff tests**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  from validate_per_image import (
      diff_oracles, MismatchCategory, Mismatch, summarize
  )


  def test_diff_identical_oracles_has_no_mismatches(tmp_path):
      a = tmp_path / "a.tsv"
      b = tmp_path / "b.tsv"
      content = (
          "path\tstatus\tformat\ttext\n"
          "img1.png\tdecoded\tQR_CODE\thello\n"
          "img2.png\tnot_found\t\t\n"
      )
      a.write_text(content, encoding="utf-8")
      b.write_text(content, encoding="utf-8")
      mismatches = list(diff_oracles(a, b))
      assert mismatches == []


  def test_diff_detects_missing_decode():
      """Java decoded, C did not — MISSING_DECODE."""
      java_rows = [OracleRow("x.png", "decoded", "QR_CODE", "hello")]
      c_rows = [OracleRow("x.png", "not_found", "", "")]
      mismatches = list(diff_oracles(java_rows, c_rows))
      assert len(mismatches) == 1
      assert mismatches[0].category == MismatchCategory.MISSING_DECODE
      assert mismatches[0].path == "x.png"


  def test_diff_detects_false_positive():
      """C decoded, Java did not — FALSE_POSITIVE."""
      java_rows = [OracleRow("x.png", "not_found", "", "")]
      c_rows = [OracleRow("x.png", "decoded", "QR_CODE", "noise")]
      mismatches = list(diff_oracles(java_rows, c_rows))
      assert [m.category for m in mismatches] == [MismatchCategory.FALSE_POSITIVE]


  def test_diff_detects_wrong_format():
      java_rows = [OracleRow("x.png", "decoded", "QR_CODE", "hello")]
      c_rows = [OracleRow("x.png", "decoded", "DATA_MATRIX", "hello")]
      mismatches = list(diff_oracles(java_rows, c_rows))
      assert [m.category for m in mismatches] == [MismatchCategory.WRONG_FORMAT]


  def test_diff_detects_wrong_text():
      java_rows = [OracleRow("x.png", "decoded", "QR_CODE", "hello")]
      c_rows = [OracleRow("x.png", "decoded", "QR_CODE", "world")]
      mismatches = list(diff_oracles(java_rows, c_rows))
      assert [m.category for m in mismatches] == [MismatchCategory.WRONG_TEXT]


  def test_diff_multi_barcode_missing_one_decode():
      java_rows = [
          OracleRow("m.png", "decoded", "EAN_13", "0001"),
          OracleRow("m.png", "decoded", "QR_CODE", "hello"),
      ]
      c_rows = [OracleRow("m.png", "decoded", "QR_CODE", "hello")]
      mismatches = list(diff_oracles(java_rows, c_rows))
      # C is missing the EAN_13 barcode — categorize as MISSING_DECODE
      assert len(mismatches) == 1
      assert mismatches[0].category == MismatchCategory.MISSING_DECODE
      assert mismatches[0].path == "m.png"


  def test_summarize_groups_by_category():
      mismatches = [
          Mismatch("a.png", MismatchCategory.MISSING_DECODE, "", ""),
          Mismatch("b.png", MismatchCategory.MISSING_DECODE, "", ""),
          Mismatch("c.png", MismatchCategory.FALSE_POSITIVE, "", ""),
      ]
      summary = summarize(mismatches)
      assert summary[MismatchCategory.MISSING_DECODE] == 2
      assert summary[MismatchCategory.FALSE_POSITIVE] == 1
      assert summary[MismatchCategory.WRONG_FORMAT] == 0
  ```

- [ ] **Step 2: Run to verify failure**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -k "diff_ or summarize_" -v
  ```

  Expected: FAIL with `ImportError: cannot import name 'diff_oracles'`.

- [ ] **Step 3: Extend `validate_per_image.py` with the diff logic + CLI**

  Append to `c-zxing/tools/validate_per_image.py`:

  ```python
  import enum
  import sys
  from collections import defaultdict
  from typing import Union


  class MismatchCategory(enum.Enum):
      MISSING_DECODE = "MISSING_DECODE"      # Java decoded, C did not
      FALSE_POSITIVE = "FALSE_POSITIVE"      # C decoded, Java did not
      WRONG_FORMAT   = "WRONG_FORMAT"        # Both decoded, format differs
      WRONG_TEXT     = "WRONG_TEXT"          # Both decoded, same format, text differs


  @dataclass(frozen=True)
  class Mismatch:
      path: str
      category: MismatchCategory
      java_detail: str     # compact description of java outcome
      c_detail: str        # compact description of c outcome


  def _group_by_path(rows: Iterable[OracleRow]) -> dict[str, list[OracleRow]]:
      g: dict[str, list[OracleRow]] = defaultdict(list)
      for r in rows:
          g[r.path].append(r)
      return g


  def _outcome_key(rows: list[OracleRow]) -> list[tuple[str, str]]:
      """Return a sorted list of (format, text) tuples for decoded rows, or [] if not_found."""
      if len(rows) == 1 and rows[0].status == "not_found":
          return []
      return sorted((r.format, r.text) for r in rows if r.status == "decoded")


  def diff_oracles(
      java: Union[Path, Iterable[OracleRow]],
      c:    Union[Path, Iterable[OracleRow]],
  ) -> Iterator[Mismatch]:
      """Yield a Mismatch for every image whose outcomes differ.

      Accepts either a TSV path (parsed via parse_oracle_tsv) or an iterable
      of OracleRow objects (for in-memory tests).
      """
      java_rows = list(parse_oracle_tsv(java)) if isinstance(java, Path) else list(java)
      c_rows    = list(parse_oracle_tsv(c))    if isinstance(c, Path)    else list(c)
      java_by   = _group_by_path(java_rows)
      c_by      = _group_by_path(c_rows)

      all_paths = sorted(set(java_by) | set(c_by))
      for p in all_paths:
          jk = _outcome_key(java_by.get(p, [OracleRow(p, "not_found", "", "")]))
          ck = _outcome_key(c_by.get(p,    [OracleRow(p, "not_found", "", "")]))
          if jk == ck:
              continue
          if jk and not ck:
              yield Mismatch(p, MismatchCategory.MISSING_DECODE,
                             _detail(jk), _detail([]))
              continue
          if ck and not jk:
              yield Mismatch(p, MismatchCategory.FALSE_POSITIVE,
                             _detail([]), _detail(ck))
              continue
          # Both decoded but differ.
          # Prefer the most specific category: WRONG_TEXT if formats match
          # and only text differs; otherwise WRONG_FORMAT; otherwise MISSING_DECODE
          # (for the case where C decoded a different subset of a multi-barcode).
          j_fmts = {f for f, _ in jk}
          c_fmts = {f for f, _ in ck}
          if j_fmts == c_fmts and len(jk) == len(ck):
              yield Mismatch(p, MismatchCategory.WRONG_TEXT,
                             _detail(jk), _detail(ck))
          elif j_fmts != c_fmts and len(jk) == 1 and len(ck) == 1:
              yield Mismatch(p, MismatchCategory.WRONG_FORMAT,
                             _detail(jk), _detail(ck))
          else:
              # Partial overlap on multi-barcode (Java decoded more/less than C).
              yield Mismatch(p, MismatchCategory.MISSING_DECODE,
                             _detail(jk), _detail(ck))


  def _detail(key: list[tuple[str, str]]) -> str:
      if not key:
          return "not_found"
      return "; ".join(f"{f}:{_truncate(t)}" for f, t in key)


  def _truncate(s: str, n: int = 48) -> str:
      return s if len(s) <= n else s[:n - 1] + "…"


  def summarize(mismatches: Iterable[Mismatch]) -> dict[MismatchCategory, int]:
      out = {cat: 0 for cat in MismatchCategory}
      for m in mismatches:
          out[m.category] += 1
      return out


  # ── CLI ──────────────────────────────────────────────────────────────

  def _main(argv: list[str]) -> int:
      import argparse
      ap = argparse.ArgumentParser(description="Diff C zxing TSV against Java oracle TSV.")
      ap.add_argument("--java",  required=True, help="Java oracle TSV (golden)")
      ap.add_argument("--c",     required=True, help="C emit-oracle TSV")
      ap.add_argument("--verbose", "-v", action="store_true",
                      help="Print one line per mismatch")
      args = ap.parse_args(argv)

      mismatches = list(diff_oracles(Path(args.java), Path(args.c)))
      summary = summarize(mismatches)
      total = sum(summary.values())

      if args.verbose:
          for m in mismatches:
              print(f"{m.category.value}\t{m.path}\tjava={m.java_detail}\tc={m.c_detail}")

      print(f"Total mismatches: {total}", file=sys.stderr)
      for cat, n in summary.items():
          print(f"  {cat.value:<18} {n}", file=sys.stderr)

      return 0 if total == 0 else 1


  if __name__ == "__main__":
      sys.exit(_main(sys.argv[1:]))
  ```

- [ ] **Step 4: Run the diff tests**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -k "diff_ or summarize_" -v
  ```

  Expected: all pass.

- [ ] **Step 5: Run all tests**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v
  ```

  Expected: all pass.

- [ ] **Step 6: Smoke-test the CLI against the small oracle**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  c-zxing/zxing -s small --emit-oracle-tsv /tmp/c_small.tsv
  python3 c-zxing/tools/validate_per_image.py \
      --java c-zxing/golden/small-oracle.tsv \
      --c    /tmp/c_small.tsv \
      -v 2>&1 | tail -20
  ```

  Expected: some nonzero mismatch count (current C is at 18/22 as well, so total may be small — but the tool should run cleanly and report a rollup).

- [ ] **Step 7: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/validate_per_image.py c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: implement validate_per_image.py diff logic and CLI"
  ```

---

## Task 10: Implement `verify_digest.sh`

**Files:**
- Create: `c-zxing/tools/verify_digest.sh`
- Modify: `c-zxing/tools/test_oracle_format.py` (add digest test)

- [ ] **Step 1: Add a test for the digest check**

  Append to `c-zxing/tools/test_oracle_format.py`:

  ```python
  EXPECTED_SMALL_DIGEST   = "04f4a7b47096581eb50cee952eef21eacf609a22"
  EXPECTED_DEFAULT_DIGEST = "4d8f1787b6f99db19a391449fe5284ffc7a75541"


  @pytest.mark.skipif(not BENCHMARK_DIR.exists(), reason="DaCapo data missing")
  def test_verify_digest_tool_reports_mismatch_cleanly_for_current_c(tmp_path):
      """verify_digest.sh should run cleanly and print the computed digest,
      even when it doesn't match the expected one (which is the current state
      of c-zxing at phase 0)."""
      binary = _build_c_binary()
      script = SCRIPT_DIR / "verify_digest.sh"
      result = subprocess.run(
          ["bash", str(script), "small"],
          cwd=str(ZXING_DIR.parent),
          capture_output=True, text=True,
      )
      # Tool runs to completion; return code may be 0 (match) or 1 (mismatch) — both valid.
      assert result.returncode in (0, 1), \
          f"verify_digest.sh crashed (rc={result.returncode}):\nSTDOUT:\n{result.stdout}\nSTDERR:\n{result.stderr}"
      assert EXPECTED_SMALL_DIGEST in (result.stdout + result.stderr), \
          f"expected digest string not mentioned in output:\n{result.stdout}\n{result.stderr}"
  ```

- [ ] **Step 2: Run to verify failure**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_verify_digest_tool_reports_mismatch_cleanly_for_current_c -v
  ```

  Expected: FAIL (script does not exist).

- [ ] **Step 3: Create `verify_digest.sh`**

  Create `c-zxing/tools/verify_digest.sh`:

  ```bash
  #!/usr/bin/env bash
  # Verify c-zxing stdout digest matches DaCapo's expected digest for a given size.
  # Usage: tools/verify_digest.sh <small|default>
  #
  # Exit codes:
  #   0 - digests match
  #   1 - digests differ (the normal case during phase 0, improves over phases 2-6)
  #   2 - tooling error (binary missing, javac missing, etc.)
  set -euo pipefail

  SIZE="${1:?usage: verify_digest.sh <small|default>}"
  SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
  ZXING_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
  REPO_ROOT="$(cd "$ZXING_DIR/.." && pwd)"
  DACAPO_JAR="$REPO_ROOT/dacapo-23.11-MR2-chopin.jar"
  BINARY="$ZXING_DIR/zxing"

  case "$SIZE" in
      small)   EXPECTED=04f4a7b47096581eb50cee952eef21eacf609a22 ;;
      default) EXPECTED=4d8f1787b6f99db19a391449fe5284ffc7a75541 ;;
      *) echo "unknown size: $SIZE" >&2; exit 2 ;;
  esac

  if [ ! -x "$BINARY" ]; then
      echo "ERROR: $BINARY not built. Run 'make -C c-zxing' first." >&2
      exit 2
  fi
  if [ ! -f "$DACAPO_JAR" ]; then
      echo "ERROR: $DACAPO_JAR not found." >&2
      exit 2
  fi

  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  STDOUT="$TMP/stdout.log"

  # Run C binary and capture stdout only. stderr must go to the void for now
  # (phase 1 audits stray stderr writes; phase 0 only validates the tool).
  ( cd "$REPO_ROOT" && "$BINARY" -s "$SIZE" ) > "$STDOUT" 2>/dev/null

  COMPUTED_LINE="$(java -cp "$DACAPO_JAR" org.dacapo.harness.FileDigest -t "$STDOUT")"
  COMPUTED="${COMPUTED_LINE##* }"  # last whitespace-separated field

  echo "size=$SIZE expected=$EXPECTED computed=$COMPUTED"
  if [ "$COMPUTED" = "$EXPECTED" ]; then
      echo "PASS"
      exit 0
  else
      echo "FAIL (digest mismatch — expected for phase 0, resolves in phases 2–6)"
      exit 1
  fi
  ```

  Make executable:

  ```bash
  chmod +x c-zxing/tools/verify_digest.sh
  ```

- [ ] **Step 4: Run the digest test**

  ```bash
  cd c-zxing/tools && python3 -m pytest test_oracle_format.py::test_verify_digest_tool_reports_mismatch_cleanly_for_current_c -v
  ```

  Expected: 1 passed (regardless of whether digest matches; the test only checks that the tool runs cleanly and mentions the expected digest).

- [ ] **Step 5: Run manually for clarity**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  c-zxing/tools/verify_digest.sh small; echo "exit=$?"
  ```

  Expected output pattern:
  ```
  size=small expected=04f4a7b... computed=<some-sha1>
  FAIL (digest mismatch — expected for phase 0, resolves in phases 2–6)
  exit=1
  ```

- [ ] **Step 6: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/verify_digest.sh c-zxing/tools/test_oracle_format.py
  git commit -m "phase0: add verify_digest.sh wrapper around DaCapo FileDigest"
  ```

---

## Task 11: Baseline report — current C mismatch numbers

**Files:**
- Create: `c-zxing/golden/baseline-report-phase0.md`

Record the starting point so later phases can quantify their impact.

- [ ] **Step 1: Run baseline for `-s small`**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  c-zxing/zxing -s small --emit-oracle-tsv /tmp/c_small_baseline.tsv
  python3 c-zxing/tools/validate_per_image.py \
      --java c-zxing/golden/small-oracle.tsv \
      --c    /tmp/c_small_baseline.tsv \
      2> /tmp/small_summary.txt

  cat /tmp/small_summary.txt
  ```

  Record the output (total + per-category counts). You'll paste these into the baseline report.

- [ ] **Step 2: Run baseline for `-s default`**

  ```bash
  c-zxing/zxing -s default --emit-oracle-tsv /tmp/c_default_baseline.tsv
  python3 c-zxing/tools/validate_per_image.py \
      --java c-zxing/golden/default-oracle.tsv \
      --c    /tmp/c_default_baseline.tsv \
      2> /tmp/default_summary.txt

  cat /tmp/default_summary.txt
  ```

  Record the output.

- [ ] **Step 3: Run digest check baselines**

  ```bash
  c-zxing/tools/verify_digest.sh small > /tmp/small_digest.txt 2>&1 || true
  c-zxing/tools/verify_digest.sh default > /tmp/default_digest.txt 2>&1 || true
  cat /tmp/small_digest.txt /tmp/default_digest.txt
  ```

- [ ] **Step 4: Write the baseline report**

  Create `c-zxing/golden/baseline-report-phase0.md` with the captured numbers substituted in:

  ```markdown
  # c-zxing Phase 0 Baseline Report

  **Date:** 2026-04-16
  **Commit:** <git rev-parse HEAD — fill in>
  **Host:** <uname -a short — fill in>

  Captured before any Phase 1–7 work begins. These numbers represent the
  state of `c-zxing` against the frozen Java oracle at the start of the
  default-parity project. Every later phase MUST reduce these numbers.

  ## -s small (22 images)

  ### Digest
  | Expected | Computed | Match |
  |---|---|---|
  | `04f4a7b47096581eb50cee952eef21eacf609a22` | `<from /tmp/small_digest.txt>` | <YES/NO> |

  ### Per-image mismatches (vs small-oracle.tsv)
  | Category | Count |
  |---|---|
  | Total mismatches | <N> |
  | MISSING_DECODE   | <N> |
  | FALSE_POSITIVE   | <N> |
  | WRONG_FORMAT     | <N> |
  | WRONG_TEXT       | <N> |

  ## -s default (1254 images)

  ### Digest
  | Expected | Computed | Match |
  |---|---|---|
  | `4d8f1787b6f99db19a391449fe5284ffc7a75541` | `<from /tmp/default_digest.txt>` | <YES/NO> |

  ### Per-image mismatches (vs default-oracle.tsv)
  | Category | Count |
  |---|---|
  | Total mismatches | <N> |
  | MISSING_DECODE   | <N> |
  | FALSE_POSITIVE   | <N> |
  | WRONG_FORMAT     | <N> |
  | WRONG_TEXT       | <N> |

  ## Notes

  - Oracle regenerated from `javase-3.5.2-jar-with-dependencies.jar` with `TRY_HARDER=true` and all formats enabled, using `GenericMultipleBarcodeReader` for multi-barcode support.
  - C binary built with default `Makefile` target (no allocator variants).
  - Tools used: `tools/gen_java_oracle.java`, `tools/validate_per_image.py`, `tools/verify_digest.sh`.
  ```

  Fill in the `<…>` placeholders with real values captured in Steps 1–3.

- [ ] **Step 5: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/golden/baseline-report-phase0.md
  git commit -m "phase0: record c-zxing baseline mismatch numbers before parity work"
  ```

---

## Task 12: `make test-fidelity` target

**Files:**
- Modify: `c-zxing/Makefile`

- [ ] **Step 1: Add the target**

  In `c-zxing/Makefile`, extend the `.PHONY` line (around line 37) to include `test-fidelity`:

  ```makefile
  .PHONY: all clean test test-equivalence test-fidelity allocator-variants
  ```

  Append at the end of the file (after the `clean:` rule):

  ```makefile
  # Fidelity gates for default-size parity (phase 0 infrastructure).
  # Verifies C-zxing output against frozen Java oracle (golden TSVs) and
  # DaCapo digest. Fails loud on regression; runs both sizes.
  test-fidelity: $(TARGET)
  	@set -e; \
  	cd tools && python3 -m pytest test_oracle_format.py -v; \
  	cd ..; \
  	./zxing -s small   --emit-oracle-tsv /tmp/c_small_fid.tsv   >/dev/null; \
  	./zxing -s default --emit-oracle-tsv /tmp/c_default_fid.tsv >/dev/null; \
  	python3 tools/validate_per_image.py --java golden/small-oracle.tsv   --c /tmp/c_small_fid.tsv   || echo "[small] per-image mismatches"; \
  	python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_default_fid.tsv || echo "[default] per-image mismatches"; \
  	tools/verify_digest.sh small   || echo "[small] digest mismatch"; \
  	tools/verify_digest.sh default || echo "[default] digest mismatch"; \
  	rm -f /tmp/c_small_fid.tsv /tmp/c_default_fid.tsv
  ```

  **Note for the reader:** the `|| echo` pattern on validate_per_image and verify_digest is intentional — at phase 0 exit, those four checks are *expected to report mismatches*. The target still succeeds so CI doesn't block phase-0 merge. Later phases will flip these into hard failures (tracked in phase 7's plan).

- [ ] **Step 2: Run the target**

  ```bash
  cd c-zxing && make test-fidelity
  ```

  Expected: pytests pass, then validate/verify print mismatch rollups (non-fatal), then target exits 0.

- [ ] **Step 3: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/Makefile
  git commit -m "phase0: add make test-fidelity target wiring all four gates"
  ```

---

## Task 13: Tools documentation

**Files:**
- Create: `c-zxing/tools/README.md`

- [ ] **Step 1: Write the README**

  Create `c-zxing/tools/README.md`:

  ```markdown
  # c-zxing fidelity tools

  Phase-0 validation harness for the default-size parity project
  (see `docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md`).

  ## Files

  | File | Purpose |
  |---|---|
  | `gen_java_oracle.java` | Java program. Walks a corpus, decodes each image with ZXing + `GenericMultipleBarcodeReader`, writes one TSV row per decode (or per not_found). UTF-8 locked. |
  | `regen_oracle.sh`      | Compiles and runs `gen_java_oracle.java` for a given size (`small` or `default`), writing `../golden/<size>-oracle.tsv`. |
  | `validate_per_image.py`| Diffs the C-emitted TSV against the Java oracle TSV. Categorizes mismatches as `MISSING_DECODE`, `FALSE_POSITIVE`, `WRONG_FORMAT`, `WRONG_TEXT`. Exits 0 only if zero mismatches. |
  | `verify_digest.sh`     | Runs the C binary, pipes stdout through DaCapo's `FileDigest -t`, compares to expected. |
  | `test_oracle_format.py`| pytest suite for the TSV schema, oracle generator, diff logic, and digest tool. |

  ## TSV schema

  ```
  path<TAB>status<TAB>format<TAB>text
  ```

  - `path`: relative to `dacapo-23.11-MR2-chopin/dat/zxing/`
  - `status`: `decoded` or `not_found`
  - `format`: ZXing `BarcodeFormat` name (`QR_CODE`, `AZTEC`, `UPC_A`, …), empty when `not_found`
  - `text`: UTF-8 decoded text, empty when `not_found`; `\t`, `\n`, `\r`, `\\` escaped.
  - Multi-barcode images: N consecutive rows with same `path`, sorted by `(format, text)`.
  - First line: exact literal header `path\tstatus\tformat\ttext\n`.
  - LF-only line endings, UTF-8 encoding.

  ## Usage

  ```bash
  # Regenerate Java oracles (only when upstream data changes)
  ./regen_oracle.sh small
  ./regen_oracle.sh default

  # Emit the C-side TSV
  ../zxing -s default --emit-oracle-tsv /tmp/c.tsv

  # Compare
  python3 validate_per_image.py \
      --java ../golden/default-oracle.tsv \
      --c    /tmp/c.tsv \
      --verbose

  # Check digest
  ./verify_digest.sh default

  # All of the above wrapped up in one Make target
  make -C .. test-fidelity
  ```

  ## Invariants (enforced by tests)

  - Java oracle regeneration is byte-deterministic across repeated runs (locale pinned; single-threaded).
  - `small-oracle.tsv` has exactly 18 `decoded` rows and 4 `not_found` rows across 22 unique paths.
  - `default-oracle.tsv` has exactly 963 paths with ≥1 `decoded` row, 291 `not_found` paths, 1254 unique paths total.
  - C's `--emit-oracle-tsv` output passes `parse_oracle_tsv` (schema-valid).
  ```

- [ ] **Step 2: Commit**

  ```bash
  cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
  git add c-zxing/tools/README.md
  git commit -m "phase0: document c-zxing fidelity tools and TSV schema"
  ```

---

## Exit criteria (verify before declaring Phase 0 done)

All must pass:

- [ ] `cd c-zxing/tools && python3 -m pytest test_oracle_format.py -v` — all tests green.
- [ ] `c-zxing/golden/small-oracle.tsv` and `c-zxing/golden/default-oracle.tsv` exist, are committed, and have the expected row counts (22 paths / 1254 paths; 18 / 963 decodes).
- [ ] `c-zxing/golden/baseline-report-phase0.md` exists, is committed, and contains numeric totals (not placeholders).
- [ ] `make -C c-zxing test-fidelity` exits 0 and prints rollups for both sizes.
- [ ] `c-zxing zxing -s small --emit-oracle-tsv <path>` produces a schema-valid TSV.
- [ ] Oracle byte-determinism test passes (3 consecutive regenerations of `small-oracle.tsv` match).

None of the following need to pass yet (they're phase-1-and-later targets):

- Digest match for `-s small` or `-s default`.
- Zero per-image mismatches at either size.
- No stray stderr writes from the C binary.

---

## Self-review notes (from writing-plans self-review pass)

**Spec coverage check:**
- ✅ `tools/gen_java_oracle.java` (spec 2.5) — Tasks 2–4.
- ✅ Frozen `golden/{small,default}-oracle.tsv` (spec 2.5) — Tasks 5–6.
- ✅ `tools/validate_per_image.py` (spec 2.5) — Tasks 1, 9.
- ✅ `tools/verify_digest.sh` (spec 2.5) — Task 10.
- ✅ `--emit-oracle-tsv` mode in `zxing.c` (spec 3.2, 3.6) — Task 8.
- ✅ Baseline C mismatch numbers per category (spec Phase 0 exit criteria) — Task 11.
- ✅ `make test-fidelity` target (spec Phase 0 exit criteria) — Task 12.
- ✅ Reproducibility across 3 re-runs (spec Phase 0 exit criteria) — Task 7.
- ✅ Oracle thread-count independence audit (spec 4.3) — *deferred*. The determinism test in Task 7 uses the default (single-threaded) invocation only. A broader thread-count sweep is listed in spec Phase 0 but is a sanity-check for Java behavior, not a blocker. If Phase 1 reveals cross-thread drift, add it retroactively.

**Placeholder scan:** no "TBD", no "TODO", no "handle edge cases". The baseline report template has `<...>` placeholders that are explicitly filled in during Task 11 Step 4 with captured numeric values — these are instructions, not plan-failures.

**Type consistency:**
- `OracleRow`, `Mismatch`, `MismatchCategory`, `diff_oracles`, `parse_oracle_tsv`, `summarize` — names consistent across Tasks 1, 9.
- Java class name `GenJavaOracle` in file `gen_java_oracle.java` — consistent across Tasks 2, 3, 4, 5.
- `--emit-oracle-tsv` flag name — consistent across Tasks 8, 9, 11, 12.
