# Allocation Pressure Fidelity

**Question this scorecard answers:** Do the C ports exert allocator pressure
comparable to their Java DaCapo counterparts, or do they short-circuit
allocation in ways that invalidate them as a GC-vs-malloc baseline?

**Method:** Capture Java allocation profiles via JFR (`-XX:-UseTLAB`) for
deep-dive exact runs where tractable, and via `-Xlog:gc*` aggregate captures
for the rest. Capture C profiles via `--alloc-stats`. Compute Java/C ratios
and classify per `|log2(ratio)|` bands: 0.5x–2x **matched**, 2x–5x **noted**,
greater than 5x **flagged**. The per-row verdict is the worst classification
across allocation count, allocated bytes, and peak RSS / Java heap.

**Current capture set:** refreshed 2026-05-04 on `ip-172-31-24-155`
(AWS aarch64, OpenJDK 21.0.10, Ubuntu 24.04). The current bundle is mixed:

- `luindex` uses **exact** JFR + `-XX:-UseTLAB`
- `biojava`, `graphchi`, `lusearch`, `sunflow`, `xalan`, and `zxing` use
  **aggregate** `-Xlog:gc*`

The paper-facing table is mirrored in:
`perf_harness/results/2026-05-03-cpp-supplement-v2/allocation_fidelity_current.md`.

## Current Scorecard

| Benchmark | Mode | Byte ratio | RSS ratio | Verdict |
|-----------|:----:|-----------:|----------:|:--------|
| c-xalan | aggregate | 2.21x | 55.20x | flagged (RSS flag) |
| c-lusearch | aggregate | 189.46x | 1.49x | flagged (bytes flag) |
| c-luindex | exact | 0.78x | 1.12x | noted (count note) |
| c-sunflow | aggregate | 5131.13x | 29.06x | flagged (bytes flag, RSS flag) |
| c-graphchi | aggregate | 3.13x | 4.88x | noted (bytes note, RSS note) |
| c-biojava | aggregate | 1128364.25x | 138.51x | flagged (bytes flag, RSS flag) |
| c-zxing | aggregate | 3.46x | 3.66x | noted (bytes note, RSS note) |

## Headline Finding

Only `luindex` lands close to Java on total allocated bytes and working-set
size. `graphchi` and `zxing` are in the noted band: different, but still in
the same broad regime. `xalan`, `lusearch`, `sunflow`, and `biojava` remain
materially different from Java on allocator pressure.

That means the strong version of the claim "the C port performs the same memory
management work as Java, only under malloc/free instead of GC" is not supported
for most of the suite. What the current data does support is a more careful
claim: some ports are allocator-faithful enough for a direct GC-vs-malloc
comparison, while others are better interpreted as language-level end-to-end
implementations with different allocation shapes.

## Per-Benchmark Pattern

**c-luindex.** The strongest apples-to-apples comparison in the suite. Java
allocates about 3.7x more objects, but total bytes are slightly lower on Java
than on C (`0.78x`) and peak memory is nearly matched (`1.12x`). The main gap
is object granularity, not gross allocation pressure.

**c-graphchi.** Still in the same broad regime. Java allocates about `3.13x`
more bytes and reaches `4.88x` the peak heap/RSS footprint. This is a
difference worth noting, but not a total collapse of comparability.

**c-zxing.** The refreshed default-size capture is much less extreme than the
older small-size snapshot. Java allocates `3.46x` more bytes and `3.66x` more
peak memory, putting it in the noted rather than flagged band.

**c-xalan.** Allocated bytes are only `2.21x` apart, which is fairly close,
but peak memory diverges sharply (`55.20x`). The current result is therefore
flagged on working set rather than bytes.

**c-lusearch.** Still heavily allocation-divergent. Even with the current
aggregate capture, Java allocates `189.46x` more bytes while peak memory stays
close (`1.49x`). This looks like a high-churn short-lived-object workload on
the Java side rather than a large steady-state heap footprint.

**c-sunflow.** Still the clearest non-fidelity case. The C port allocates
almost nothing compared with Java (`5131.13x` byte ratio), so this comparison
does not isolate GC-vs-malloc on equivalent allocation work.

**c-biojava.** Still the most extreme mismatch. The native port allocates only
kilobytes while Java allocates gigabytes, so allocator work is not comparable.

## Implication for the Study

The current allocation-fidelity data supports three tiers:

1. `luindex`: closest allocator match; strongest direct GC-vs-malloc case.
2. `graphchi`, `zxing`: broadly comparable, but with meaningful allocation-gap
   caveats.
3. `xalan`, `lusearch`, `sunflow`, `biojava`: allocator-divergent enough that
   any direct GC-vs-malloc interpretation needs an explicit caveat.

For the paper, the cleanest framing is:

- Use `luindex` as the strongest allocator-faithful benchmark.
- Treat `graphchi` and `zxing` as secondary, caveated comparisons.
- Treat `xalan`, `lusearch`, `sunflow`, and `biojava` as output-equivalent but
  allocation-divergent ports.

## Supporting Files

- Scorecard:
  `scratch/alloc_scorecard_current_remote.md`
- Per-benchmark blocks:
  `perf_harness/results_alloc_fidelity/*_default_fidelity_block.md`
- Raw JSON summaries:
  `perf_harness/results_alloc_fidelity/*_default_{c,java}.json`

## Caveat

`lusearch` is currently represented by an aggregate-mode Java capture rather
than an exact JFR deep-dive. The attempted exact capture hit a 4 GB JFR file
cap and a very long `jfr print` post-processing path. The aggregate row is
still usable for a paper caveat table, but it should not be described as an
exact per-allocation-count measurement.
