# cpp-biojava Pilot — C++/shared_ptr Variants of c-biojava

**Date:** 2026-04-22
**Status:** Design approved, pending implementation plan
**Scope:** Pilot study — extend the Hertz-Berger replication with a third memory-management data point by building C++ `shared_ptr` variants of one benchmark (`c-biojava`). Decide from the results whether to extend to the other 6 in-scope benchmarks.

## 1. Goal

Add a **third row** to the study's comparison table:

| Model | How it's measured today |
|---|---|
| Java + stock GC | DaCapo 23.11 jar on the JVM |
| C + malloc/free | `c-biojava` (and the other 6 ports) |
| **C++ + shared_ptr** | **New — this pilot** |

The existing C ports are not modified. Two new C++ variants are added for `c-biojava` only:

- **A1** — the existing C algorithms wrapped in `std::shared_ptr`. Measures "RC overhead on known-good algorithms."
- **A3c** — BioJava's `AAProperties` + `core.sequence` class graph mirrored in C++ with `shared_ptr` and virtual methods, same algorithms inside the virtuals. Measures "RC + object-graph overhead, algorithms held constant."

If the pilot shows meaningful signal, the decision gate in §9 specifies how to extend the variants to other benchmarks.

## 2. Why a pilot, and why biojava

**Why pilot.** Converting all 7 benchmarks to A1 + A3 is weeks of work with no guarantee of a publishable signal. Running the smallest in-scope benchmark both ways first is ~1 week and tells us whether the methodology is worth extending.

**Why biojava.** Smallest C port (950 LOC), already byte-identical vs the Java reference at all three sizes, real BioJava Java source available, streaming pattern gives genuine per-record allocation traffic. Caveat flagged upfront: most objects are short-lived (refcount never exceeds 1 in practice), so A1 may show negligible RC signal. That is itself an informative outcome — see §9.

## 3. Directory layout

```
benchmarks/
├── c-biojava/              # existing — untouched
├── cpp-biojava/            # new
│   ├── CMakeLists.txt      # parent, adds both subdirs
│   ├── alloc_track.cpp     # shared T1 override (operator new/delete)
│   ├── alloc_track.hpp
│   ├── a1/                 # shared_ptr-wrapped C algorithms
│   │   ├── CMakeLists.txt
│   │   ├── biojava.{hpp,cpp}
│   │   ├── fasta.{hpp,cpp}
│   │   ├── properties.{hpp,cpp}
│   │   ├── formatter.{hpp,cpp}
│   │   ├── constraints.{hpp,cpp}  # data tables (reused from c-biojava)
│   │   ├── main.cpp
│   │   └── test_*_main.cpp
│   └── a3/                 # BioJava class-graph mirror
│       ├── CMakeLists.txt
│       ├── IPeptideProperties.{hpp,cpp}
│       ├── PeptidePropertiesImpl.{hpp,cpp}
│       ├── Compound.{hpp,cpp}
│       ├── AminoAcidCompound.{hpp,cpp}
│       ├── CompoundSet.{hpp,cpp}
│       ├── AminoAcidCompoundSet.{hpp,cpp}
│       ├── Sequence.{hpp,cpp}
│       ├── ProteinSequence.{hpp,cpp}
│       ├── FastaReader.{hpp,cpp}
│       ├── Constraints.{hpp,cpp}
│       ├── Formatter.{hpp,cpp}
│       ├── Main.cpp
│       └── test_*_main.cpp
```

## 4. A1 design — shared_ptr wrap of existing C algorithms

**Rule:** every heap allocation the C port makes becomes a `std::shared_ptr<T>`, regardless of whether the usage is actually aliased. The point is to force Java-like reference semantics so the measurement captures RC overhead, not "what an idiomatic C++ programmer would do."

| C port | A1 C++ |
|---|---|
| `struct ProteinSequence { char *header; char *seq; size_t len; }` | `class ProteinSequence { std::string header; std::string seq; }`, held as `std::shared_ptr<ProteinSequence>` |
| `TRACKED_MALLOC(sizeof(T))` | `std::make_shared<T>(...)` |
| `TRACKED_STRDUP(s)` | `std::make_shared<std::string>(s)` |
| Ownership transfer (caller frees) | `shared_ptr<T>` copy/move |
| Non-owning read parameter | `const T&` or raw `const T*` |
| Explicit `TRACKED_FREE` | destructor runs at scope exit |

**File-to-file map from c-biojava:**

- `biojava.c` → `biojava.cpp` + `main.cpp` (driver loop)
- `fasta.c` → `fasta.cpp` (FASTA reader, now returning `shared_ptr<ProteinSequence>`)
- `properties.c` → `properties.cpp` (10 free functions; no forced OO layer — that's what A3 is for)
- `formatter.c` → `formatter.cpp` (`Math.round` HALF-UP formatter, unchanged)
- `constraints.c` → `constraints.cpp` (data tables, reused verbatim)
- `alloc_track.c` → `../alloc_track.cpp` (shared with A3 — see §6)

**Methodological note.** Because biojava is streaming, most `shared_ptr`s in A1 have refcount 1 for their entire lifetime. The compiler can and will elide redundant refcount ops at `-O2`. If A1 numbers match C numbers closely, the interpretation is: "RC on refcount-1-dominant workloads is free." That is a legitimate scientific finding, not a null result — and it informs whether to test A1 on higher-churn benchmarks (lusearch, xalan) next.

## 5. A3c design — BioJava class-graph mirror

The characteristic pattern in real BioJava that A3 must preserve: **a protein sequence is not a string — it is a `List<AminoAcidCompound>`**, where each compound is a shared, interned object. Skipping this pattern would make A3c indistinguishable from A1.

### Class graph

Mirrors `org.biojava.nbio.aaproperties.*` + `org.biojava.nbio.core.sequence.*`:

```
IPeptideProperties (abstract base)
  └── PeptidePropertiesImpl
        getMolecularWeight(ProteinSequence) -> double   [virtual]
        getAbsorbance(ProteinSequence, bool) -> double  [virtual]
        getInstabilityIndex(...) -> double              [virtual]
        getAliphaticIndex(...) -> double                [virtual]
        getGravyIndex(...) -> double                    [virtual]
        getIsoelectricPoint(...) -> double              [virtual]
        getNetCharge(ProteinSequence, double pH) -> double  [virtual]
        getAAComposition(...) -> map<shared_ptr<AminoAcidCompound>, double>  [virtual]
        (10 virtuals total, one per Java property method)

Compound (abstract)
  └── AminoAcidCompound
        shortName, longName, molecularWeight

CompoundSet<T extends Compound> (abstract — templated)
  └── AminoAcidCompoundSet   (singleton)
        unordered_map<string, shared_ptr<AminoAcidCompound>>  canonical AAs
        getCompoundForString(string) -> shared_ptr<AminoAcidCompound>

AbstractSequence<T> (abstract — templated)
  └── ProteinSequence
        vector<shared_ptr<AminoAcidCompound>> compounds
        string header, cleanedSequence

AbstractSequenceReader (abstract)
  └── FastaReader
        nextSequence() -> shared_ptr<ProteinSequence>

Constraints (singleton — pKa tables, DIWV matrix, hydrophobicity, absorbance)
```

### Key structural properties

- **Every heap object is `shared_ptr`.** No raw owning pointers, no `unique_ptr`.
- **No `final`.** Virtuals must not be devirtualizable; the cost of dynamic dispatch is part of what A3 measures.
- **Compound interning.** `AminoAcidCompoundSet` holds a static `unordered_map<string, shared_ptr<AminoAcidCompound>>` with 20 canonical AAs. Every sequence-parse call to `getCompoundForString` returns the same `shared_ptr` — allocations are cheap, but the **refcount traffic is real** (atomic increment per character).
- **Sequence = vector of compound references.** A 500-AA sequence stores 500 `shared_ptr<AminoAcidCompound>` entries. Parse incurs 500 atomic increments; destruction incurs 500 atomic decrements.
- **Algorithms held constant.** Each virtual method's body matches the C port line-for-line (same formulas, same `Math.round` HALF-UP formatter, same Expasy bisection for pI, same literal `charAt(0)`/`charAt(length-1)` for net charge). This is the critical methodological constraint: **object graph varies, algorithms do not.** Any A1↔A3 delta is attributable to the object graph, not to math differences.
- **Constants reused.** `Constraints` loads the same tables from `constraints.cpp` that the C port uses.

### Correctness gate

A3 must produce **byte-identical CSV** vs the Java AAProperties reference across all three sizes — same bar as `c-biojava`. Validation reuses `test_biojava_equivalence.py` pointed at the A3 binary.

## 6. Allocation tracking (T1 + T3)

Two independent measurements that should agree. If they disagree, one is wrong; CI fails loudly.

### T1 — global `operator new`/`delete` override

One file, `cpp-biojava/alloc_track.cpp`, linked into both A1 and A3:

```cpp
void* operator new(std::size_t n)   { record(n); return std::malloc(n); }
void* operator new[](std::size_t n) { record(n); return std::malloc(n); }
void  operator delete(void* p) noexcept             { record_free(); std::free(p); }
void  operator delete[](void* p) noexcept           { record_free(); std::free(p); }
void  operator delete(void* p, std::size_t) noexcept   { record_free(); std::free(p); }
void  operator delete[](void* p, std::size_t) noexcept { record_free(); std::free(p); }
```

`record()` increments `alloc_count`, `alloc_bytes`, and the 8-slot `alloc_by_bucket[]` — same symbols and same bucket boundaries as `c-biojava/alloc_track.c`, so the harness `--alloc-stats` parser works unchanged.

**Covers:** `new T`, `new T[]`, `std::make_shared<T>` (object + control block = 2 calls unless `make_shared` merges them, which we let the stdlib handle), `std::string` spill, `std::vector` growth, `std::unordered_map` node allocation, anything else that lands in the heap.

**Toggled at runtime** via env var `BIOJAVA_CPP_TRACK_ALLOCS=1`. When off, `operator new` reduces to `malloc` with no counter traffic — no measurement skew for non-stats runs.

**Concurrency.** biojava is single-threaded by default (`-t 1`). Counters are plain `long`. If `-t N > 1` is ever used, swap to `std::atomic<long>` — biojava's workload does not currently use multi-threading.

### T3 — external validation

At end of each run, read `mallinfo2()` and print `uordblks + hblkhd` to stderr alongside T1's `alloc_bytes`. They should agree within ~5% (T3 includes allocator overhead bytes; T1 is request-size only). Drift > 20% fails CI — something is uncounted.

Also keep the harness's existing `rss_poller` (peak RSS via `/proc/self/status`) — independent of both counters, third axis of confirmation.

## 7. Build integration

### Compiler and flags

- **Standard:** C++17 (`std::make_shared`, `std::optional`, `std::string_view` — no C++20 dependency).
- **Warnings:** `-Wall -Wextra -Wpedantic -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual` (C flags + three C++-specific: missing virtual dtor on polymorphic base is the biggest risk in A3).
- **Compiler:** GCC on the Linux measurement host, Clang on macOS for dev — same versions as the C build.

### Build matrix

12 binaries total. Primary measurement is `-O2` + glibc (matches the C baseline). Other rows are allocator sweep + opt-level sensitivity.

```
Target name             Opt    Allocator    Purpose
────────────────────────────────────────────────────────────────
biojava_a1              -O2    glibc        Primary A1
biojava_a3              -O2    glibc        Primary A3
biojava_a1_mimalloc     -O2    mimalloc     Allocator sweep
biojava_a3_mimalloc     -O2    mimalloc
biojava_a1_jemalloc     -O2    jemalloc
biojava_a3_jemalloc     -O2    jemalloc
biojava_a1_tcmalloc     -O2    tcmalloc
biojava_a3_tcmalloc     -O2    tcmalloc
biojava_a1_O0           -O0    glibc        Opt sensitivity
biojava_a3_O0           -O0    glibc
biojava_a1_O3           -O3    glibc        Opt sensitivity
biojava_a3_O3           -O3    glibc
```

All 12 must produce byte-identical CSV — algorithmic fidelity is invariant to opt level and allocator.

### CMake integration

Reuse `benchmarks/cmake/AllocatorVariants.cmake` — it already autodetects mimalloc/jemalloc/tcmalloc via `pkg-config` and creates `<target>_<allocator>` variants. Adding C++ targets is mechanical — the same macro works for C++.

Allocator interposition works the same way as the C ports: our `operator new` calls `std::malloc`, the allocator library replaces `malloc`/`free` at link time, T1 counters remain accurate.

## 8. Harness integration

### benchmarks.yaml entries

```yaml
biojava-cpp-a1:
  binary: cpp-biojava/a1/biojava_a1
  sizes: [small, default, large]
  data_setup: ../c-biojava/data
  validation: test_biojava_equivalence.py
  allocator_variants: true
  opt_variants: [O0, O2, O3]

biojava-cpp-a3:
  binary: cpp-biojava/a3/biojava_a3
  sizes: [small, default, large]
  data_setup: ../c-biojava/data
  validation: test_biojava_equivalence.py
  allocator_variants: true
  opt_variants: [O0, O2, O3]
```

If `opt_variants` does not already exist in `registry.py`, add it. Default to `[O2]` for existing entries so behavior is unchanged. `allocator_variants` already exists.

### Sweep command

```bash
python3 -m perf_harness.run_harness \
    --benchmarks biojava,biojava-cpp-a1,biojava-cpp-a3 \
    --size small,default,large \
    --trials 5
```

### Aggregation and plots

`aggregate.py` / `plots.py` iterate over whatever `benchmarks.yaml` contains — no changes required. Results land in the same JSONL with three rows per size per trial.

## 9. Decision criterion

This is the section that makes the pilot falsifiable. Outcome at `-O2`/default/5-trial median drives what happens next. "Different" = 10% wall-clock delta with Mann-Whitney U p<0.05. Allocation count delta is informative but not gating (A3 will have more allocations by construction). Peak RSS delta >20% is reported but not gating on its own.

### Outcome X — A1 ≈ A3 ≈ C (all within thresholds)

**Reading:** shared_ptr is free *and* the class graph is free on a streaming workload. The optimizer handles it all.

**Follow-up:** do **not** extend C++ variants to the other benchmarks on the basis of biojava alone. Test one more heavy-churn benchmark (c-lusearch, 2.2M allocs/default) before deciding. If lusearch also shows no delta, C++ variants are not adding a publishable data point and the extension stops.

### Outcome Y — A1 ≈ C, A3 >> C

**Reading:** RC per se is cheap; class graph + virtual dispatch are what cost.

**Follow-up:** extend **A3** to c-lusearch and c-luindex. This is the most scientifically interesting outcome — the A1↔A3 delta bounds the "algorithmic-choice confounder" that A1 otherwise has no answer to. A3 becomes the publishable third row.

### Outcome Z — A1 >> C, A3 ≥ A1

**Reading:** RC has measurable cost across the board; class graph adds another layer.

**Follow-up:** extend **A1** to all 7 benchmarks (tractable path). Do A3 on c-lusearch to confirm the delta holds. A1 becomes the publishable third row; A3 stays a sidebar methodology check.

### Opt-level sensitivity

The `-O0` and `-O3` columns answer a secondary question: how much of any delta does the optimizer hide? If A3 looks bad at `-O0` but matches A1 at `-O2`, that is a compiler-optimization story, not a memory-model story, and should be reported as such.

## 10. Validation and testing

### Correctness gate (blocks all measurement)

Both A1 and A3 binaries must produce **byte-identical CSV** vs the Java AAProperties reference at small, default, and large. Reuse `test_biojava_equivalence.py`, pointed at each new binary. Any byte difference is a port bug; no performance numbers are reported until this passes.

### Unit tests

Mirror the C port's four test binaries for each variant:

- `test_fasta_main` — FASTA parser with `cleanSequence`
- `test_formatter_main` — `Math.round` HALF-UP formatter
- `test_properties_main` — 10 property calculators against golden values
- `test_equivalence_main` — full-pipeline check on a small input

A3-specific additional tests:

- **Interning check:** two calls to `AminoAcidCompoundSet::getCompoundForString("A")` return the same `shared_ptr` (identity, not just equality).
- **Virtual dispatch check:** compiled with a `-fno-devirtualize` sanity build, verify vtable symbols remain referenced and calls go through `call *(vtable+offset)` (checked via `objdump -d`).

### T1 ↔ T3 agreement check

At the end of every run, `abs(T1.alloc_bytes - T3.mallinfo2.uordblks) / T1.alloc_bytes` must be < 5% (expected — T3 includes allocator metadata). CI fails if > 20%.

## 11. Out of scope for this pilot

- **Other benchmarks** (luindex, lusearch, sunflow, xalan, graphchi, zxing). Deferred until after §9 decision gate.
- **A2** — idiomatic modern C++ with `unique_ptr` + values. A different question; could be a follow-up axis if signal justifies.
- **Pure-RC-only variant** — `shared_ptr` but no virtual methods, sitting between A1 and A3. Skipped; the two-point pilot is enough signal to drive the decision.
- **PGO, LTO.** Keep the build simple. `-O2` without LTO is the reference. Added later if results justify.
- **GEM5 simulation.** The C++ binaries will work with `gem5_java_runner.sh` via the same path as the C binaries — no extra work — but GEM5 numbers are not a gating requirement for the pilot.

## 12. Effort estimate

| Phase | Estimate |
|---|---|
| A1 implementation (mostly mechanical wrap of 950 LOC) | 1–2 focused sessions |
| A3 implementation (genuine class-graph design + 10 virtuals) | 3–5 focused sessions |
| Harness + build wiring (CMake, benchmarks.yaml, registry fields) | 1 session |
| Validation + CI setup | 1 session |
| Measurement runs on Linux host + analysis | 1 session |
| **Total** | **~1 week focused work** |

If A3 design takes longer than 5 sessions, that is itself data: it tells us A3 is not tractable at scale for the remaining 6 benchmarks, and the §9 decision should favor A1-only extension regardless of the measurement outcome.

## 13. Open questions for implementation-plan phase

- Exact `operator new` signature set — do we need the C++17 aligned `new` overloads (`operator new(size_t, std::align_val_t)`)? Probably yes; add them.
- Whether `AminoAcidCompoundSet` should be a true singleton (Meyer's static) or a global `shared_ptr` — needs to decide what "the set exists for the program's lifetime" looks like under T1 counting.
- Whether `make_shared<ProteinSequence>` pooling (via `std::pmr`) should be available as a fourth axis. Deferred to follow-up; not in the pilot.

These are resolved during the writing-plans phase, not here.
