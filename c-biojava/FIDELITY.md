# c-biojava Fidelity Assessment

## Status: INCLUDED in study

Byte-identical CSV output against DaCapo's BioJava `AAProperties` jar at all
three preset sizes (small, default, large).

## Equivalence

| Aspect | C | Java | Match |
|--------|---|------|:-----:|
| Properties computed | 10 (MW, Abs T/F, Ext T/F, Instab, Aliph, GRAVY, pI, NetCh@7, comp×20) | Same | Exact |
| CSV header | 31 columns | Same | Exact |
| Numeric rounding | `Math.round(v * 10^4) / 10^4` (NOT BigDecimal HALF_UP) | Same | Exact |
| Double formatting | Java `Double.toString` (decimal/scientific split, trailing-zero trim) | Same | Exact |
| Composition order | A R N D C E Q G H I L K M F P S T W Y V (LinkedHashMap insertion order) | Same | Exact |
| pI variant | Expasy (default for `-a`) — bisection on [0, 14], tol 1e-4, max 2000 iters | Same | Exact |
| Net charge variant | Expasy — uses `cPk[26][3]` Cterm/Nterm/sidechain table | Same | Exact |
| `cleanSequence` rule | non-canonical chars (B/J/O/U/X/Z, gaps, etc.) replaced with '-' | Same | Exact |
| 16S rRNA handling | A/C/G/T treated as Ala/Cys/Gly/Thr (canonical AAs) | Same | Exact |

## Verification

```bash
make
make test-unit
make test-equivalence    # byte-compares all three sizes vs golden
```

`golden/biojava_{small,default}.out` are committed. The large golden is
intentionally not committed because it is generated benchmark output; regenerate
it from a local DaCapo extraction via `make generate-goldens` when running the
slow large equivalence gate.

## Known Differences (language-level allocation shape, not fidelity)

These are the differences the study deliberately measures:

- **Composition map**: Java allocates a fresh `LinkedHashMap<AminoAcidCompound,
  Double>` per sequence, with 20 boxed `Double` values. C writes to a 20-entry
  `double` array on the stack of `compute_all`.
- **Dipeptide lookup**: Java concatenates two 1-char `String`s and queries
  `HashMap<String, Double>` per residue pair. C indexes a `double diwv[20][20]`
  matrix directly. No String churn.
- **FASTA reader**: Java uses `BufferedReader` plus per-line `String`
  allocations. C uses a streaming `getline`-driven loop with reused per-record
  buffers (`name`, `residues`).
- **ProteinSequence object graph**: Java materializes one `ProteinSequence`
  object per record, then a fresh `ProteinSequence` after `Utils.cleanSequence`,
  then per-property auxiliary objects. C operates on bare `char[]` plus
  stack `PropertyRow`.

## The 16S rRNA Quirk

DaCapo's `default` (22 MB) and `large` (244 MB) inputs are 16S ribosomal RNA
(nucleotide alphabet ACGT with `-`/`.` gap chars), not protein sequences.
BioJava's default `AminoAcidCompoundSet` accepts `A`/`C`/`G`/`T` as valid
amino-acid codes (Ala/Cys/Gly/Thr). Properties computed on rRNA inputs are
biologically meaningless, but the computation is deterministic. `c-biojava`
mirrors this quirk by construction: the canonical-20 set is hard-coded as
`"ARNDCEQGHILKMFPSTWYV"` and any other A-Z byte (B, J, O, U, X, Z) is treated
exactly like a gap (`'-'`) — the same rule BioJava's `Utils.cleanSequence`
applies before invoking the property functions.

## BioJava Quirks Replicated

1. **`Math.round` rounding (not BigDecimal HALF_UP)**: positive halves go up
   (away from zero), negative halves also go up (toward zero). Matches
   `BioJava.Utils.roundToDecimals`.

2. **First/last char endpoint scan with 25-char cap**: `getIsoelectricPoint`
   bisection uses a SCAN-for-first-valid-AA in the first 25 chars (and
   symmetric scan from the end). For long sequences with all-gap tails (like
   PF00104's 577-char aligned records), the scan often returns -1 for one or
   both endpoints — this is faithfully reproduced.

3. **Net charge uses literal first/last char (no scan)**: unlike pI, the
   `getNetCharge` path uses `charAt(0)` and `charAt(length-1)` directly. Even
   when these are gap chars (idx invalid), the contribution is gated to 0.

4. **Spelling**: BioJava ships `ApliphaticIndex` (sic) and the C port preserves
   the column header verbatim.

## Validation Surface

- `test_fasta_main`: cleanSequence quirks (gap replacement, 16S handling),
  multi-record streaming with reused buffers.
- `test_properties_main`: each property against hand-verified Java reference
  values for three sequences (MKFLVLL, ACGT, WYCC) plus length-1 edge case.
- `test_formatter_main`: round_half_up (Math.round semantics), Java
  Double.toString edge cases, CSV header / row format.
- `test_biojava_equivalence.py`: byte-identical CSV at small/default/large +
  determinism check on small.
- `test_biojava_workload.py`: --alloc-stats sanity (alloc/free balanced,
  multiple size buckets exercised).
## Allocation Pressure (vs Java DaCapo, default size)

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

| Metric | C | Java | Ratio |
|---|---:|---:|:---:|
| Allocated bytes | 8.41 KB | 9.05 GB | 1128364.25× |
| Peak RSS / heap | 1.62 MB | 224.00 MB | 138.51× |

**Verdict: flagged** (bytes flag, RSS flag)
