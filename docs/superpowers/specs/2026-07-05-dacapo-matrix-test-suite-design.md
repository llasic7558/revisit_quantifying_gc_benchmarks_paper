# DaCapo Matrix Test Suite — Design

**Date:** 2026-07-05
**Status:** Approved design, ready for implementation planning
**Scope:** A Java-first, input-parametrized differential test harness (`dacapo_matrix`)
that validates native C/C++ benchmark ports against **real DaCapo** execution across a
*matrix of varied inputs*, not a single fixed fixture.

---

## 1. Problem & Goal

Today each port is validated by a per-port `test_<name>_equivalence.py` that diffs the
port's output against a bespoke Java reference tool (e.g. `LuceneTermDumper.java`) on **one
fixed input** (e.g. `enwiki-anarchism-abydos.md`). A port can therefore be tuned to pass on
that single file while silently diverging on other inputs.

**Primary goal: input breadth.** Run the same workload through *many varied inputs* so that a
passing port means it is robust across inputs, not fitted to one fixture. Secondary effects
(a reusable data-driven framework, a porting-workflow gate) fall out of the design but are
not the headline.

**Non-goal:** This is a *correctness* gate. It is deliberately **separate from `perf_harness`**
(timing/measurement stays in `perf_harness/benchmarks.yaml`).

---

## 2. Key Finding That Shapes the Design

DaCapo benchmark inputs are declared as per-size argument lists in
`META-INF/cnf/<bench>.cnf` inside the DaCapo jar. Example (`luindex.cnf`):

```
size small   args "--linedoc", "${DATA}/luindex/enwiki-anarchism-abydos.md"
size default args "--linedoc", "${DATA}/luindex/enwiki-anarchism-abydos.md", "${DATA}/luindex/enwiki-abydos-copleston.md"
size large   args "--linedoc", "${DATA}/luindex/enwiki-1.txt", "${DATA}/luindex/enwiki-2.txt"
  output stdout digest 0x6ab9...,  "index/segments_1" bytes 154;
```

Because inputs are just harness args keyed by a size name, we can **define new size stanzas**
pointing at our own sliced/synthetic files. DaCapo then runs its *real* harness + real upstream
library on those inputs, writes real output artifacts to the scratch directory, and emits a real
stdout digest. This reconciles the two constraints that first appeared to conflict: **"drive real
DaCapo"** and **"custom sliced/synthetic inputs."**

### Benchmarks split into two input-shapes

| Shape | Benchmarks | "Input breadth" means |
|---|---|---|
| **File-driven** (swap `${DATA}` paths) | luindex, zxing, lusearch, biojava, graphchi | Slice real corpora + synthesize new files, injected as custom size stanzas |
| **Parameter-driven** (numeric args, fixed workload) | sunflow (`res`, `samples`), h2 (`txns`, `scale`), xalan (`iters`) | Sweep numeric knobs. **xalan is nearly a fixed workload → flagged low-value** for this axis; kept only for regression pinning |

---

## 3. Decisions (locked)

| Decision | Choice |
|---|---|
| Primary goal | Input breadth |
| Input sources | Slice real DaCapo data **+** synthetic generated, chosen per benchmark |
| Coverage | All active C ports **and** C++ ports; suite designed **Java-first** |
| Java oracle | Drive **real DaCapo** |
| Fork A — input injection | **cnf overlay on classpath** (Stage 0 spike proves precedence; repackaged-jar is the documented fallback) |
| Fork B — port diff target | **Reduce DaCapo's real scratch artifact** to canonical form (bespoke dumper only as per-benchmark fallback when the scratch artifact is opaque) |

---

## 4. Architecture

Lives at `benchmarks/dacapo_matrix/`. Reuses `benchmarks/conftest.py` comparison utilities.

```
                       ┌──────────────────────── per benchmark ─────────────────────────┐
input spec (YAML)  ──►  materialize input  ──►  Java lane: real DaCapo  ──► scratch artifact ─┐
  (name, source,          (slice/generate         (cnf overlay + -s <name>)                    ├─► reduce ─► canonical form ─► DIFF
   dacapo args)            files if custom)     Native lane: c-*/cpp-* port ──► port artifact ─┘         (conftest utils)
```

Both lanes are reduced by the **same** reducer, guaranteeing apples-to-apples comparison.

### Components (each single-purpose)

1. **`inputs.yaml`** — source of truth for the input matrix. Per benchmark, a list of entries:
   `name`, `kind` (`dacapo-builtin` | `sliced` | `synthetic`), generation params (seed, size,
   slice range), and the DaCapo `args` template.
2. **`materialize.py`** — turns a custom input entry into concrete files on disk.
   Deterministic: slice real `${DATA}` corpora by line/byte range, or seeded synthetic
   generation. `dacapo-builtin` entries are no-ops. Writes a manifest with sha256s.
3. **`cnf_overlay.py`** — reads DaCapo's in-jar `<bench>.cnf`, appends a `size <name> args …`
   stanza referencing the materialized files, writes an overlay cnf into a directory placed
   **ahead of the jar on the classpath**.
4. **`dacapo_runner.py`** — invokes real DaCapo
   (`java -cp <overlay>:<jar> Harness <bench> -s <name> --scratch-directory <dir> -n 1
   --no-pre-iteration-gc`), returns the scratch dir + captured stdout/stderr and its digest.
5. **`reducers/<bench>.py`** — reduces a benchmark's raw output (DaCapo scratch artifact *or*
   a port artifact) to one canonical structure. One reducer, two callers.
6. **`port_runner.py`** — runs the matching `c-*`/`cpp-*` binary on the *same* materialized
   input, returns its artifact.
7. **`test_matrix.py`** — pytest suite parametrized over `(benchmark, input_name, port)`;
   asserts port-vs-DaCapo canonical equality/threshold, plus a Java-vs-Java digest-pin
   regression per input.

### Goldens (two tiers)

- **(a) Digests** — DaCapo stdout/artifact digests per input, **committed** (tiny) as
  regression pins so a Java-side change is caught without a full re-run.
- **(b) Reduced artifacts** — full canonical forms, **gitignored**, regenerated with
  `--regenerate` (mirrors today's convention).

---

## 5. Per-Benchmark Input Matrix

Beyond the built-in DaCapo sizes (always included as matrix entries):

| Benchmark | Input kind | Custom matrix entries | Canonical artifact |
|---|---|---|---|
| **luindex** | file-swap linedoc | sliced enwiki article ranges (small/mid/large); synthetic seeded linedoc (unicode-heavy, dup-heavy, single-doc, near-empty) | term table (doc_count, total_freq) reduced from DaCapo's scratch Lucene index |
| **zxing** | file-swap image dir | sub-dirs slicing the barcode corpus by symbology; synthetic-generated barcodes if feasible | sorted decoded-payload list |
| **lusearch** | file-swap index+queries + numeric | query-count / query-set-size sweeps; synthetic query sets | ranked results (doc_id, rank, score) from `lusearch.out` |
| **graphchi** | file-swap matrix + iters | sliced netflix matrix sizes; iteration-count sweep; synthetic sparse matrices | factorization output vector / RMSE |
| **biojava** | file-swap fasta | sliced FASTA (seq-count ranges); synthetic seeded FASTA | alignment output from `biojava.out` |
| **sunflow** | numeric | resolution × samples sweep | reduced PPM (pixel-agreement / PSNR, existing utils) |
| **h2** | numeric | scale × transaction-count sweep; seed variation | DB end-state digest / row counts |
| **xalan** | numeric (fixed workload) | iteration-count only — **low-value**, kept for regression pinning | transformed HTML (tags/text overlap) |

---

## 6. Comparison Policy

Reuse `conftest.py` utilities. Per-benchmark thresholds live beside the reducer (as today).

- **Exact** (byte/structural equality) where the port is exact: luindex terms, zxing payloads.
- **Threshold-based** where inherently approximate: sunflow (PSNR/pixel-agreement), lusearch
  (BM25 score relative error), h2 (row counts / digest tolerance).

Each input records: pass/fail, the metric value, and a saved `test_outputs/` diff artifact for
visual inspection.

---

## 7. Workflow Integration

- **pytest markers:** `-m dacapo_matrix` (full matrix); `-m "dacapo_matrix and quick"`
  (built-in sizes + one custom input per benchmark) for fast local iteration.
- **Porting definition-of-done:** add a stage to `How_to_Convert_benchmark.md` — "wire the
  port into `dacapo_matrix` and pass its input matrix" replaces single-fixture validation as
  the completion gate.
- **CI-friendly:** the `quick` subset runs on macOS (compile/test only, no perf). It needs the
  DaCapo jar + data locally and `pytest.skip`s cleanly when absent — same pattern as existing
  suites.
- **Not** wired into `perf_harness`. This is a correctness gate; timing stays separate.

---

## 8. Testing the Harness Itself

Unit tests that run **without DaCapo present**:

- `materialize.py` — determinism: same seed/range → identical sha256.
- `cnf_overlay.py` — produces a valid, parseable size stanza; overlay dir precedes jar.
- `reducers/<bench>.py` — golden reduced form from a tiny committed fixture.

---

## 9. Rollout / Staging

Large scope (8 C ports + several C++ ports). Staged, each stage independently shippable and
committing the submodule pointer.

- **Stage 0 — Spike (hard gate):** prove cnf-overlay classpath precedence on luindex. If it
  fails, fall back to the repackaged-jar mechanism before proceeding.
- **Stage 1 — Framework + luindex:** full `dacapo_matrix` framework and luindex fully wired
  (all input kinds) as the reference implementation.
- **Stage 2 — File-swap benchmarks:** zxing, lusearch, graphchi, biojava.
- **Stage 3 — Parameter benchmarks:** sunflow, h2, xalan.
- **Stage 4 — C++ ports:** reuse the same reducers/matrix (C++ ports share canonical artifacts
  with their C siblings); update `How_to_Convert_benchmark.md` and docs.

---

## 10. Risks & Open Questions

- **cnf-overlay classpath precedence (primary risk):** DaCapo may load the in-jar cnf
  regardless of classpath order. Mitigation: Stage 0 spike; documented repackaged-jar fallback.
- **Opaque scratch artifacts:** some benchmarks may write output that is hard to reduce to a
  stable canonical form. Mitigation: per-benchmark bespoke-dumper fallback (Fork B fallback).
- **Synthetic input realism:** synthetic inputs must exercise the real code paths (e.g. valid
  linedoc/FASTA structure) or they add noise, not coverage. Reducer unit fixtures guard format.
- **Parameter-driven determinism:** h2 (TPC-C) may have stochastic elements; seed control and
  tolerance-based comparison required, else it belongs in regression-pin-only mode like xalan.
