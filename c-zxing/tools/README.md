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
- Multi-barcode images: N consecutive rows with the same `path`, sorted by `(format, text)`.
- First line: exact literal header `path\tstatus\tformat\ttext\n`.
- LF-only line endings, UTF-8 encoding.

## Usage

```bash
# Regenerate Java oracles (only when upstream data changes)
./regen_oracle.sh small
./regen_oracle.sh default

# Emit the C-side TSV (binary must run from c-zxing/ for relative input path)
cd .. && ./zxing -s default --emit-oracle-tsv /tmp/c.tsv

# Compare
python3 tools/validate_per_image.py \
    --java golden/default-oracle.tsv \
    --c    /tmp/c.tsv \
    --verbose

# Check digest
tools/verify_digest.sh default

# All of the above wrapped up in one Make target
make -C c-zxing test-fidelity
```

## Invariants (enforced by tests)

- Java oracle regeneration is byte-deterministic across repeated runs (locale pinned; single-threaded).
- `small-oracle.tsv` covers 22 unique paths: 18 with at least one `decoded` row, 4 `not_found`.
- `default-oracle.tsv` covers 1254 unique paths: 963 with at least one `decoded` row, 291 `not_found`.
- C's `--emit-oracle-tsv` output is schema-parseable (via `parse_oracle_tsv`).

## Known phase-0 limitations (closed by later phases)

- `validate_per_image.py` reads the C TSV with `errors="replace"` because C's decoders currently emit raw bytes for non-ASCII barcode content (no `StringUtils.guessCharset` port yet). Phase 6 must add charset detection for QR byte mode; after that, the parser can drop the `errors` flag.
- Default-size digest fails during phases 0–5; passes only after phase 6 closes the remaining mismatches. See `golden/baseline-report-phase0.md` for current numbers.
- `make test-fidelity` exits 0 even when digests/diffs fail (phase 0 permissiveness). Phase 7 flips these into hard failures.
