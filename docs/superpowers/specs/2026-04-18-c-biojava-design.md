# c-biojava: C Implementation of DaCapo biojava

## Scope

`c-biojava` ports DaCapo's `biojava` benchmark — BioJava's `AAProperties` tool computing 10 physico-chemical properties of protein sequences — to a standalone C program. The port targets all three DaCapo sizes (`small`, `default`, `large`) with **byte-identical CSV output** against the Java reference.

## Purpose

Extend the C benchmark suite with a sequence-processing workload whose allocation profile is dominated by:

- per-sequence temporary buffers (cleaned residue arrays)
- dipeptide-keyed hash lookups during instability-index computation
- per-property composition maps (20-entry `LinkedHashMap` in Java, small arrays in C)

This fills a gap between the existing text (c-luindex), markup (c-xalan, c-fop), database (c-h2), image (c-zxing), and rendering (c-sunflow) workloads. The workload is single-threaded and compute-bound per sequence, giving a cleaner allocation/GC contrast than the server- or framework-heavy DaCapo benchmarks.

## Benchmark Reality

DaCapo invokes `org.biojava.nbio.aaproperties.CommandPrompt.main(args)` reflectively with:

| Size | Input FASTA | Rows | Notes |
|------|-------------|------|-------|
| small | `PF00104_small.fasta` (172 KB) | ~500 protein sequences | Standard 20-AA protein FASTA |
| default | `human_assoc_gold_strains_gg16S_aligned.fasta` (22 MB) | tens of thousands | **16S rRNA** (ACGT alphabet) |
| large | `slice_28f_519R_gg_norm_tax.fasta` (244 MB) | hundreds of thousands | **16S rRNA** (ACGT alphabet) |

Args: `-i <fasta> -o <output> -a` — the `-a` flag requests all properties.

The 16S rRNA inputs are a **benchmark quirk, not a bug**. BioJava's FASTA reader uses `AminoAcidCompoundSet` by default, which accepts A/C/G/T as valid single-letter amino-acid codes (Ala/Cys/Gly/Thr). No DNA→protein translation. The computed "properties" are biologically nonsensical for rRNA input, but the computation is deterministic and digest-checkable. `c-biojava` must replicate this behavior byte-for-byte.

Benchmark is single-threaded (`thread-model single` in `biojava.cnf`).

## Porting Policy

### Near-1:1 surface

- The 10 properties and their exact algorithms (table values, rounding, pI bisection bounds).
- CSV column order, header names (spaces→underscores), row format.
- `cleanSequence()` quirks: strip `-` / `.` / whitespace, uppercase, accept ACGT as AA, drop B/J/O/U/X/Z.
- Numeric formatting: `BigDecimal` half-up rounding at 4 decimals, then `Double.toString` emission (trailing-zero trimming, `.0` for integers, scientific notation at extreme magnitudes).
- Stdout progress lines (`Completed %d%%`).

### Where C differs

- Internal data layout: stack-allocated `PropertyRow` struct instead of boxed `Double` in `LinkedHashMap`.
- Dipeptide instability lookup: `int diwv[20][20]` indexed by canonical residue ordinal, not `HashMap<String, Double>` keyed by 2-char Strings.
- FASTA reader: streaming byte-oriented C loop, not Java `BufferedReader` + line objects.
- No String churn: C uses a reusable residue buffer per record.

These differences are exactly the allocation-shape contrast we want to measure.

## Architecture

```
              ┌─────────────────────────────────────────┐
              │                biojava.c                │
              │  CLI → preset→path → iteration loop     │
              └─────┬────────────────────────┬──────────┘
                    │                        │
                    ▼                        ▼
         ┌─────────────────────┐  ┌─────────────────────┐
         │      fasta.c        │  │    formatter.c      │
         │  read_next_record() │  │  format_csv_row()   │
         │  clean_sequence()   │  │  format_progress()  │
         └─────────┬───────────┘  └──────────▲──────────┘
                   │                         │
                   │ ProteinSeq              │ PropertyRow
                   ▼                         │
         ┌─────────────────────┐             │
         │    properties.c     │─────────────┘
         │  compute_all(seq)   │
         └─────────┬───────────┘
                   │ reads
                   ▼
         ┌─────────────────────┐
         │   constraints.c     │  (generated from Java)
         │   mass[26], pka[26][3], diwv[20][20],
         │   hydropathy[26], extinction coeffs
         └─────────────────────┘
```

### Modules

**`biojava.{c,h}`** — main, CLI parsing, preset→path mapping, iteration loop, alloc-stats printing. Owns the public `ProteinSeq` and `PropertyRow` structs.

**`fasta.c`** — streaming FASTA reader. Single public function:
```c
int fasta_read_next(FastaReader *r, ProteinSeq *out);  /* 0=ok, 1=eof, -1=err */
void fasta_clean_sequence(char *residues, size_t *length);
```
Reads one record at a time; caller reuses the same `ProteinSeq` buffers across records.

**`properties.c`** — 10 property functions plus `compute_all()`. Internally uses a `charge_at_ph()` helper shared by pI bisection and net-charge-at-pH-7. Reads only from `constraints.c`; no allocation.

**`constraints.c`** — static tables extracted from `org.biojava.nbio.aaproperties.Constraints` and `PeptidePropertiesImpl`. **Auto-generated** by `ExtractConstraints.java`. Contents:
- `double aa_mass[26]` — monoisotopic AA mass by `residue - 'A'`
- `double aa_hydropathy[26]` — Kyte-Doolittle values
- `double aa_pka[26][3]` — N-term, C-term, side-chain pKa per residue letter
- `double diwv[20][20]` — Guruprasad dipeptide instability matrix, canonical AA ordering
- Extinction scalars (`EXT_W`, `EXT_Y`, `EXT_C_REDUCED`, `EXT_C_OXIDIZED`)
- `const char CANONICAL_AA[20] = "ARNDCEQGHILKMFPSTWYV"` — composition column order (matches BioJava's `LinkedHashMap` insertion order)
- `const bool accept[26]` — per-letter accept/reject decision for `cleanSequence`, derived from `AminoAcidCompoundSet.getDefault().getCompoundForString()`
- `#define PH_MIN`, `PH_MAX`, `EPSI`, `MAXLOOP` — pI bisection constants

**`formatter.c`** — two public functions:
```c
void format_csv_header(FILE *out);
void format_csv_row(const PropertyRow *row, FILE *out);
void format_progress(int percent, FILE *out);
```
Internally: `round_half_up(v, 4)` and `format_java_double(v, buf)`, both unit-tested against Java-spec samples.

**`alloc_track.c`** — shared malloc/free tracking macros; lifted verbatim from c-luindex.

**`ExtractConstraints.java`** — one-shot generator, ~80 LOC of Java. Compiled against the DaCapo biojava jar (`AAProperties-jar-with-dependencies.jar`). Run via `make regenerate-constraints` when BioJava version changes. Output committed as `constraints.c`.

## CLI

```
biojava -s small|default|large [options]    # DaCapo preset
biojava -i <fasta_file>        [options]    # manual input

Options:
  -o <path>         Output CSV path (default: scratch/biojava.out)
  -n <N>            Iterations (default: 1)
  --alloc-stats     Print malloc/free bucket stats at shutdown
```

No `-t`: benchmark is single-threaded. No `-1..-9`/`-0`/`-d`/`-x`/`-y` from AAProperties: we always emit what `-a` produces at 4-decimal precision, matching DaCapo's invocation exactly.

## Data Flow per Iteration

1. `main()` resolves input path from `-s` or takes `-i` directly, opens output file, writes CSV header.
2. `FastaReader` streams records from the input file one at a time.
3. For each record:
   - `fasta_clean_sequence()` applies BioJava quirks in place (strip `-`/`.`/whitespace; uppercase; drop B/J/O/U/X/Z; A/C/G/T retained as AAs).
   - Skip silently if length → 0.
   - `compute_all(&seq, &row)` fills a stack `PropertyRow`.
   - `format_csv_row(&row, out)` emits the line.
   - Progress lines are emitted to stdout at the same cadence and with the same format string as BioJava's `CommandPrompt`. Exact cadence (record-count- vs byte-offset-driven) and format string are captured by running the Java reference once during implementation and diffing; `format_progress()` is tuned until stdout matches byte-for-byte.
4. End of iteration: flush output. If `--alloc-stats`: dump bucket counts to stderr.

## Fidelity-Critical Details

### `cleanSequence()` quirks (fasta.c)

BioJava's `Utils.checkSequence` applied per residue:

- Whitespace (`\r\n\t ` and variants): drop.
- `-`, `.`: drop.
- Lowercase: uppercase first, then process.
- `A`, `C`, `G`, `T`: **retain** (map to Ala/Cys/Gly/Thr — the 16S quirk).
- Canonical 20 AAs (`A R N D C E Q G H I L K M F P S T W Y V`): retain.
- All other A–Z letters: follow `AminoAcidCompoundSet.getDefault()` behavior — treated as compounds if the set recognizes them, dropped otherwise. The exact per-letter accept/reject decision is **mechanically extracted** by `ExtractConstraints.java` (iterates all 26 letters, queries `getCompoundForString`) and emitted as a `const bool accept[26]` table in `constraints.c`. Zero guesswork; the implementation matches BioJava's resolution of every letter byte-for-byte.

Implementation: a 256-entry `unsigned char accept[256]` table built from `accept[26]` (lowercase folded to upper, non-alpha bytes zero except `-` `.` whitespace handled above). Checked byte-by-byte in the hot loop.

### Numeric formatting (formatter.c)

Java's `Utils.roundToDecimals(v, 4)` performs `new BigDecimal(v).setScale(4, RoundingMode.HALF_UP).doubleValue()`, then emits via `Double.toString`.

Two hand-rolled functions in `formatter.c`:

```c
double round_half_up(double v, int decimals);
void   format_java_double(double v, char *buf /* ≥32 */);
```

`format_java_double` mirrors Java's `Double.toString`:
- `|v| < 1e-3` or `|v| >= 1e7` (and v != 0) → scientific notation: `1.234E-4`
- Otherwise decimal notation with trailing zeros trimmed, but keep one trailing `.0` for integer doubles (`17.0` not `17`).
- NaN: `"NaN"`; ±∞: `"Infinity"` / `"-Infinity"`.
- Negative zero: `"-0.0"` (Java behavior).

These are locked down by ~20 unit cases in `test_formatter_main.c`, each with a manually-verified Java-generated expected string.

### pI bisection (properties.c)

Bisection narrows the pH interval where `charge_at_ph(seq, pH) = 0`. Innovagen variant (the default invoked by `-a`). pKa values pulled from `aa_pka[26][3]`.

`PH_MIN`, `PH_MAX`, `EPSI`, `MAXLOOP` are extracted verbatim from `PeptidePropertiesImpl`'s static fields by `ExtractConstraints.java` and emitted as named `#define`s in the generated `constraints.c`. Exact numeric values are discovered at extraction time, not hardcoded in this spec.

### CSV row format

Column order (30 columns):
```
SequenceName, MolecularWeight,
Absorbance_True, Absorbance_False,
ExtinctionCoefficient_True, ExtinctionCoefficient_False,
InstabilityIndex, ApliphaticIndex, AverageHydropathyValue,
IsoelectricPoint, NetCharge_pH_7,
A, R, N, D, C, E, Q, G, H, I, L, K, M, F, P, S, T, W, Y, V
```
Note: `Apliphatic` (not `Aliphatic`) is BioJava's spelling; we preserve it. Line terminator: `\n`.

## Testing

### Unit tests (standalone binaries)

**`test_fasta_main.c`** — 8–10 cases covering each `cleanSequence` quirk individually, plus record framing (multi-line sequences, empty records, trailing whitespace).

**`test_properties_main.c`** — ~15 cases:
- One case per property against a fixed short protein with hand-verified expected doubles (bit-exact).
- Edge cases: length-1 sequence, all-one-residue, all-ACGT (16S case), pI boundary conditions.

**`test_formatter_main.c`** — ~20 cases locking down Java's `Double.toString`:
- Trailing-zero trim, integer-double `.0` retention.
- Scientific-notation thresholds at both magnitudes.
- Negative zero, NaN, ±∞.
- Round-half-up edge cases: `0.12345 → 0.1235`, `−0.12345 → −0.1235`.

### Equivalence test

**`test_biojava_equivalence.py`** — for each size:
1. Run `./biojava -s <size> -o scratch/out.csv`.
2. Byte-compare `scratch/out.csv` against `golden/biojava_<size>.out` (gunzip if gzipped).
3. On mismatch: report first diverging line number, byte offset, and context.

Also: run `-s small` twice, assert byte-identical stdout and CSV (determinism).

### Workload test

**`test_biojava_workload.py`** — run `./biojava -s small --alloc-stats`, parse the bucket stats, assert:
- `alloc_count > 0` (sanity)
- `alloc_count − free_count` bounded by a small constant (global tables leaked at shutdown is OK).

### Golden files

`golden/biojava_<size>.out` produced once by a `make generate-goldens` target:
1. Runs the Java jar on each DaCapo FASTA.
2. Writes output to `golden/`.
3. Gzips `golden/biojava_large.out` (244 MB input → ~30 MB CSV → ~5 MB gzipped).

Committed to git. Regenerated only when the DaCapo biojava jar changes (practically: never).

## Build

### Makefile (follows c-luindex)

```make
CC ?= gcc
CFLAGS = -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra -Wpedantic
LDFLAGS = -lm

SRCS = biojava.c fasta.c properties.c constraints.c formatter.c alloc_track.c
TESTS = test_fasta_main test_properties_main test_formatter_main

.PHONY: all test test-unit test-equivalence setup-data allocator-variants regenerate-constraints generate-goldens
```

Allocator variants (`biojava_mimalloc`, `biojava_jemalloc`, `biojava_tcmalloc`) follow the c-luindex pkg-config detection pattern.

### CMakeLists.txt

Mirrors the c-luindex CMake file: exposes `biojava` binary and `test_*` executables as CTest targets under the unit/equivalence/workload labels used by the top-level `CMakeLists.txt`.

### Top-level integration

- Add `c-biojava` to the root `CMakeLists.txt`.
- Add `biojava` entry to `perf_harness/benchmarks.yaml` with `dacapo_args: ["-s", "{size}"]` and `oracle_csv: "../oracles/biojava_{size}_liveness.csv"`.
- Add DaCapo data pattern to the perf-harness data-files list: `dacapo-23.11-MR2-chopin/dat/biojava/*.fasta`.
- Extend `C_BENCHMARKS.md` with an entry matching the existing table format.

## Dependencies

- `libc`, `libm` (standard).
- No zlib, no ICU, no external crypto — simplest dependency footprint of any port so far.
- For `make regenerate-constraints`: JDK 11+ on PATH, `AAProperties-jar-with-dependencies.jar` from DaCapo.

## LOC Budget

| Module | Est. LOC |
|--------|---------:|
| biojava.c (main, CLI) | 150 |
| fasta.c | 120 |
| properties.c | 250 |
| constraints.c (generated) | 250 |
| formatter.c | 120 |
| alloc_track.c (shared) | 60 |
| test_fasta_main.c | 100 |
| test_properties_main.c | 180 |
| test_formatter_main.c | 150 |
| ExtractConstraints.java | 80 |
| **Total (C+Java)** | **~1460** |

Between c-luindex (863) and c-sunflow (1538). Test code is ~30% of the total, consistent with other ports.

## FIDELITY.md outline

- **Status: INCLUDED** at small, default, large.
- Equivalence table: column-by-column byte match against Java reference.
- Known differences: language-level allocation shape (LinkedHashMap vs array, String dipeptide keys vs int indices, FASTA line objects vs streaming bytes). These differences are the intended measurement, not fidelity gaps.
- The 16S rRNA quirk documented explicitly: default/large inputs are rRNA; BioJava (and c-biojava) treat A/C/G/T as amino acids by construction of `AminoAcidCompoundSet`. Output is deterministic and digest-verifiable against Java.

## Out of Scope

- XML/TSV/other output formats from AAProperties (`-x`, `-y`, `-t` flags) — DaCapo never invokes these.
- Per-AA composition for symbols outside the canonical 20 (the `-0 X` flag) — not used with `-a`.
- Secondary-structure prediction, sequence alignment, or other BioJava features — not part of this benchmark.
- Threading or parallelism — benchmark is explicitly `thread-model single`.
- DaCapo stdout digest matching under the DaCapo harness — we validate against our own Python equivalence test, same pattern as c-h2 / c-xalan / c-luindex.
