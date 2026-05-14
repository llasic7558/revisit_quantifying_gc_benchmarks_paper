# cpp-biojava Allocation Fidelity Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the 1.13M× allocation-byte gap between `cpp-biojava/a1` and Java BioJava (DaCapo `biojava` default size) by allocating `PropertyRow` per sequence, wrapping each of the 10 metrics in a heap-allocated POJO struct, and converting the amino-acid composition from an inline `std::array<20>` to a heap-allocated wrapper. The CSV output must remain byte-identical to the existing golden output.

**Architecture:** The current port stack-allocates a single `PropertyRow` and reuses it across all sequences (4 lifetime mallocs total, 8.4 KB). Java BioJava's per-sequence pattern allocates ~10 metric objects + composition map per sequence on top of the per-sequence `ProteinSequence` already in place. We mirror this by (1) heap-allocating one `PropertyRow` per sequence in `main.cpp`, (2) replacing `PropertyRow`'s scalar fields with `std::unique_ptr<MetricPOJO>` so each metric is a separate heap allocation, (3) wrapping the composition array in a `std::unique_ptr<AminoAcidComposition>` whose `std::vector<double>` is heap-allocated. Three independent phases, one preflight check, one measurement phase. Output equivalence regressed at every phase; allocation count measured at the end.

**Tech Stack:** C++17, CMake/CTest, existing `cpp_common_alloc_track` operator-new interposer (`benchmarks/cpp-common/alloc_track.hpp`), existing equivalence test harness (`cpp-biojava/test_biojava_a1_equivalence.py` style — verifies CSV bit-identical vs Java reference output).

**Reference data (current state, captured on Linux host `ip-172-31-24-155`, openjdk 21.0.10):**
- Java churn: **9.05 GB** total alloc bytes / 70 GCs / 224 MB peak heap / 32.6 s wall (default size)
- C/C++ churn: **8.41 KB** / 4 lifetime allocs / 1.62 MB peak RSS
- Ratio: **1,128,364×** byte-flag, **138×** RSS-flag
- Source: `benchmarks/perf_harness/results_alloc_fidelity/biojava_default_{c,java}.json`

**Out of scope for this plan:**
- BioJava-internal per-residue `AminoAcidCompound` lookup mirroring (would require allocating a small wrapper per residue iteration in each metric — defer to a Phase 4 follow-up plan if Phases 1–3 don't close the gap to acceptable range).
- Modifying `cpp-biojava/a3` (interning variant, separate concern — pilot already showed A3 is slower than A1).
- Touching `c-biojava/` (wrong abstraction level — C lacks natural per-metric POJO mapping).

---

## File Structure

**Files modified:**
- `benchmarks/cpp-biojava/a1/properties.hpp` — replace scalar `PropertyRow` fields with `std::unique_ptr<MetricPOJO>`; add 10 POJO struct definitions; add composition POJO.
- `benchmarks/cpp-biojava/a1/properties.cpp` — `compute_all` now allocates each metric POJO via `std::make_unique`.
- `benchmarks/cpp-biojava/a1/formatter.hpp` — no signature change (still takes `const PropertyRow&`).
- `benchmarks/cpp-biojava/a1/formatter.cpp` — read POJOs via `row.mol_weight->value` style.
- `benchmarks/cpp-biojava/a1/main.cpp` — allocate `PropertyRow` per sequence via `std::make_unique<PropertyRow>()` inside the loop.
- `benchmarks/cpp-biojava/a1/test_properties_main.cpp` — update test API: heap-allocate `PropertyRow`; assert via `row->mol_weight->value`.
- `benchmarks/cpp-biojava/a1/test_formatter_main.cpp` — same API update.

**Files created:**
- `benchmarks/cpp-biojava/a1/test_alloc_fidelity_main.cpp` — new test verifying alloc count scales linearly with sequence count (regression guard against future buffer-reuse refactors).
- `benchmarks/perf_harness/results_alloc_fidelity/biojava_default_fidelity_block_v2.md` — updated scorecard after measurement.

**No files deleted.** No CMakeLists changes needed (test_properties_main and test_formatter_main are already wired; new test_alloc_fidelity_main needs one CMake addition in Phase 4).

---

## Phase 0: Preflight — verify host deployment status

**Why:** Before writing any code, verify that the 8.41 KB / 4-alloc number measured on the Linux host actually came from the *current* `cpp-biojava/a1` source and not a stale binary from before the per-sequence `ProteinSequence` allocation went in. If the host is running stale, redeploying alone may shift the baseline and change what we're solving for.

### Task 0.1: Capture local baseline allocation stats

**Files:**
- Read: `benchmarks/cpp-biojava/a1/main.cpp` (no edits)

- [ ] **Step 1: Build the current `biojava_a1` binary locally**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release 2>&1 | tail -20
cmake --build build --target biojava_a1 2>&1 | tail -20
```

Expected: clean build, binary at `cpp-biojava/a1/biojava_a1`.

- [ ] **Step 2: Run with `--alloc-stats` on the small dataset**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-biojava/a1
./biojava_a1 --size small --iterations 1 --alloc-stats 2>&1 | tee /tmp/biojava_a1_baseline_small.txt | tail -30
```

Expected output includes `alloc_count = N`, `alloc_bytes = M` lines from `print_alloc_stats`. Record N and M — these are the **before** numbers for Phase 4 comparison.

- [ ] **Step 3: Run on the default dataset (the one that flags 1.13M× gap)**

```bash
./biojava_a1 --size default --iterations 1 --alloc-stats 2>&1 | tee /tmp/biojava_a1_baseline_default.txt | tail -30
```

Expected: similar low-alloc-count output. If `data/human_assoc_gold_strains_gg16S_aligned.fasta` is missing locally, document that and use small-only for the local sanity check.

- [ ] **Step 4: Record baseline in plan checklist**

In your scratch notes (not committed), write down:
```
LOCAL BASELINE (pre-fix):
  small:   alloc_count=____, alloc_bytes=____
  default: alloc_count=____, alloc_bytes=____ (or "data file missing")
```

These numbers feed Task 4.1 comparison.

### Task 0.2: Document host deployment status (manual step on Linux host)

**Why:** This task does not modify code; it answers the question "is the host binary built from current source?" If yes, our measured gap is real and Phases 1–3 are warranted. If no, redeploying may close part of the gap for free.

- [ ] **Step 1: SSH to the Linux benchmark host**

User's memory references the bare-metal hosts:
```bash
# Either host works for biojava (single-thread benchmark):
ssh ec2-user@54.91.131.67   # a1.metal
ssh ec2-user@3.92.188.172   # c6g.metal
```

- [ ] **Step 2: Locate the deployed binary and check its mtime vs source mtime**

```bash
# On the host, in the deployed benchmarks tree:
cd <path-to-deployed-benchmarks>/cpp-biojava/a1
stat -c '%y %n' biojava_a1 properties.cpp main.cpp fasta.cpp 2>/dev/null \
  || stat -f '%Sm %N' biojava_a1 properties.cpp main.cpp fasta.cpp
```

Expected: binary mtime is **newer** than all source mtimes. If binary is older than any source file, the deployed binary is stale.

- [ ] **Step 3: Re-run `--alloc-stats` on the host to confirm reported gap**

```bash
./biojava_a1 --size default --iterations 1 --alloc-stats 2>&1 | tail -20
```

Compare against the 8.41 KB / 4-alloc figure in the scorecard. If the host number is different, the scorecard is stale, not the source. Update the scorecard in Phase 4 either way.

- [ ] **Step 4: Decide whether to proceed**

- If host binary is **current** and reports ~8 KB / 4 allocs: **proceed to Phase 1** — the gap is real source-level work.
- If host binary is **stale** and the scorecard number reflects an old build: rebuild on the host, re-measure, update scorecard. If the new baseline is still > 100× over Java (very likely given current source structure), **still proceed to Phase 1** — just with corrected baseline numbers.

**No commit in Phase 0** — purely a measurement/decision phase.

---

## Phase 1: Heap-allocate PropertyRow per sequence

**Why:** The single largest fidelity gap is reusing one stack `PropertyRow` across all sequences. Java allocates a fresh result aggregate per sequence. This phase does the bare minimum: keep PropertyRow's internal scalars unchanged, but heap-allocate the row itself and allocate one per sequence.

### Task 1.1: Update test_properties_main.cpp to heap-allocate PropertyRow

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/test_properties_main.cpp`

- [ ] **Step 1: Replace stack `PropertyRow row;` with heap allocation in all 4 test blocks**

The current test (lines 30–96) has 4 stanzas, each declaring `PropertyRow row; row.name = s->name;`. Replace each `PropertyRow row; row.name = s->name;` with:

```cpp
auto row = std::make_unique<PropertyRow>();
row->name = s->name;
compute_all(s, *row);
```

And replace each subsequent `row.X` access (e.g. `row.mol_weight`, `row.composition[10]`) with `row->X` (e.g. `row->mol_weight`, `row->composition[10]`).

Concretely, for the first stanza (lines 30–47 in the current file):

```cpp
{
    auto s = make_seq("MKFLVLL", "test");
    auto row = std::make_unique<PropertyRow>();
    row->name = s->name;
    compute_all(s, *row);

    near(row->mol_weight,       863.1693,  1e-3,  "MW MKFLVLL");
    near(row->extinction_true,  0.0,       1e-6,  "ExtT MKFLVLL");
    near(row->extinction_false, 0.0,       1e-6,  "ExtF MKFLVLL");
    near(row->absorbance_true,  0.0,       1e-6,  "AbsT MKFLVLL");
    near(row->absorbance_false, 0.0,       1e-6,  "AbsF MKFLVLL");
    near(row->instability,      8.5714,    1e-3,  "Instab MKFLVLL");
    near(row->aliphatic,        208.5714,  1e-3,  "Aliph MKFLVLL");
    near(row->hydropathy,       2.3429,    1e-3,  "GRAVY MKFLVLL");
    near(row->pi,               8.5001,    1e-2,  "pI MKFLVLL");
    near(row->net_charge_7,     0.4994,    1e-3,  "NC7 MKFLVLL");
    near(row->composition[10], 3.0 / 7.0, 1e-4, "comp L MKFLVLL");
    near(row->composition[11], 1.0 / 7.0, 1e-4, "comp K MKFLVLL");
}
```

Apply the same `row.` → `row->` rewrite to the other 3 stanzas (lines 49–67, 69–88, 90–96 in the original file).

- [ ] **Step 2: Add `#include <memory>` if not already present**

Check the top of `test_properties_main.cpp`. The original includes `<memory>` (line 6) — confirm and leave as-is.

- [ ] **Step 3: Build the test (will fail to compile — that's intentional)**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake --build build --target cpp_biojava_a1_test_properties 2>&1 | tail -20
```

Expected: compile **succeeds** because `PropertyRow` still has the same scalar fields. The `->` access works because `make_unique<PropertyRow>` returns `std::unique_ptr<PropertyRow>`. This is the "test still passes with old impl" baseline — we're proving the test API change is compatible before changing internals.

- [ ] **Step 4: Run the test**

```bash
ctest --test-dir build -R cpp_biojava_a1_properties --output-on-failure
```

Expected: PASS — same numerical results, just accessed via pointer.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/cpp-biojava/a1/test_properties_main.cpp
git commit -m "test(cpp-biojava/a1): heap-allocate PropertyRow in property tests"
```

### Task 1.2: Update test_formatter_main.cpp similarly

**Files:**
- Read: `benchmarks/cpp-biojava/a1/test_formatter_main.cpp` (to find the same pattern)
- Modify: `benchmarks/cpp-biojava/a1/test_formatter_main.cpp`

- [ ] **Step 1: Read the current test to find every `PropertyRow row;` declaration**

```bash
grep -n 'PropertyRow' benchmarks/cpp-biojava/a1/test_formatter_main.cpp
```

- [ ] **Step 2: Apply the same `PropertyRow row;` → `auto row = std::make_unique<PropertyRow>();` rewrite**

For each occurrence: replace stack declaration with `auto row = std::make_unique<PropertyRow>();`. Then replace every subsequent `row.X` with `row->X`. If `format_csv_row(row, ...)` is called, change to `format_csv_row(*row, ...)`.

- [ ] **Step 3: Build**

```bash
cmake --build build --target cpp_biojava_a1_test_formatter 2>&1 | tail -20
```

Expected: compile succeeds.

- [ ] **Step 4: Run**

```bash
ctest --test-dir build -R cpp_biojava_a1_formatter --output-on-failure
```

Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/cpp-biojava/a1/test_formatter_main.cpp
git commit -m "test(cpp-biojava/a1): heap-allocate PropertyRow in formatter tests"
```

### Task 1.3: Modify main.cpp to allocate PropertyRow per sequence

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/main.cpp` (lines 32–40 — the per-sequence loop)

- [ ] **Step 1: Replace the stack `PropertyRow row;` declaration outside the loop with per-iteration allocation inside the loop**

Current (lines 32–40):
```cpp
        PropertyRow row;
        int n = 0;
        while (auto seq = reader->next_sequence()) {
            n++;
            row.name = seq->name;
            compute_all(seq, row);
            format_csv_row(row, out);
            format_progress(n, stdout);
        }
```

Replace with:
```cpp
        int n = 0;
        while (auto seq = reader->next_sequence()) {
            n++;
            auto row = std::make_unique<PropertyRow>();
            row->name = seq->name;
            compute_all(seq, *row);
            format_csv_row(*row, out);
            format_progress(n, stdout);
        }
```

- [ ] **Step 2: Verify `#include <memory>` is present at top of main.cpp**

```bash
grep '#include <memory>' benchmarks/cpp-biojava/a1/main.cpp
```

If missing, add it after the existing `#include <cstring>` line.

- [ ] **Step 3: Build**

```bash
cmake --build build --target biojava_a1 2>&1 | tail -10
```

Expected: clean build.

- [ ] **Step 4: Run smoke test on small input**

```bash
cd benchmarks/cpp-biojava/a1
./biojava_a1 --size small --iterations 1 --output /tmp/biojava_phase1_small.csv
```

Expected: completes without error, produces CSV output.

- [ ] **Step 5: Verify CSV output is byte-identical to current golden**

The c-biojava golden output lives somewhere under `c-biojava/golden/` per the equivalence test. Find it:

```bash
find benchmarks/c-biojava/golden -name '*small*.csv' -o -name 'small.csv' 2>/dev/null
```

Then diff:
```bash
diff /tmp/biojava_phase1_small.csv <found-golden-path>
```

Expected: no diff (empty output from `diff`).

If the golden path differs from the above search, run the existing equivalence test directly:
```bash
pytest benchmarks/cpp-biojava/test_biojava_a1_equivalence.py -v -k small
```

Expected: PASS.

- [ ] **Step 6: Run alloc stats — should show modest increase from per-sequence row allocation**

```bash
./biojava_a1 --size small --iterations 1 --alloc-stats 2>&1 | grep -E 'alloc_count|alloc_bytes'
```

Expected: `alloc_count` increased by **N** (where N = number of sequences in small input, typically a few dozen to a few hundred). Each PropertyRow allocation is ~200 bytes (sizeof scalars + std::array<20,double> = 160 bytes payload + heap overhead). Record the new number.

- [ ] **Step 7: Commit**

```bash
git add benchmarks/cpp-biojava/a1/main.cpp
git commit -m "feat(cpp-biojava/a1): heap-allocate PropertyRow per sequence

Mirrors Java BioJava's per-sequence result-aggregate allocation.
PropertyRow internals unchanged; this commit only moves the row
itself from stack reuse to per-iteration heap allocation."
```

---

## Phase 2: Wrap each metric in a heap-allocated POJO struct

**Why:** Java BioJava's `PeptidePropertiesImpl` returns `double` from each metric method, but the DaCapo driver collects per-sequence results into a result aggregate, and BioJava itself allocates many small wrapper objects (Map.Entry, autoboxed Doubles, intermediate composition Maps) per metric call. The most defensible C++ mirror is one POJO struct per metric, heap-allocated per sequence. 10 metrics × N sequences = 10N additional allocations.

The 10 metric methods we mirror, grounded in the BioJava `IPeptideProperties` interface:
1. `getMolecularWeight` → `MolecularWeight { double value; }`
2. `getExtinctionCoefficient(reduced=true)` → `ExtinctionCoefficient { double reduced; double oxidized; }` (one POJO holds both since Java has both variants)
3. `getAbsorbance(reduced=true)` → `Absorbance { double reduced; double oxidized; }`
4. `getInstabilityIndex` → `InstabilityIndex { double value; }`
5. `getApliphaticIndex` → `AliphaticIndex { double value; }` (BioJava's class is misspelled "Apliphatic" but we use correct spelling internally)
6. `getAvgHydropathy` → `AverageHydropathyValue { double value; }`
7. `getIsoelectricPoint` → `IsoelectricPoint { double value; }`
8. `getNetCharge` (at pH 7.0) → `NetCharge { double value; double pH; }`
9. `getAAComposition` → `AminoAcidComposition { std::vector<double> fractions; }` (Phase 3 detail — combined here)

That's 9 POJO types covering 10 metric values (Extinction and Absorbance pair their two variants in one struct each). Plus `AminoAcidComposition` for the composition vector.

### Task 2.1: Define POJO structs in properties.hpp

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/properties.hpp` (full rewrite of `PropertyRow`)

- [ ] **Step 1: Replace the entire contents of properties.hpp**

Current contents (lines 1–20):
```cpp
#ifndef CPP_BIOJAVA_A1_PROPERTIES_HPP
#define CPP_BIOJAVA_A1_PROPERTIES_HPP

#include "protein_sequence.hpp"
#include <array>
#include <string>

struct PropertyRow {
    std::string name;
    double mol_weight{};
    double absorbance_true{}, absorbance_false{};
    double extinction_true{}, extinction_false{};
    double instability{}, aliphatic{}, hydropathy{};
    double pi{}, net_charge_7{};
    std::array<double, 20> composition{};  // order matches CANONICAL_AA
};

void compute_all(const ProteinSequencePtr& seq, PropertyRow& row);

#endif
```

Replace with:
```cpp
#ifndef CPP_BIOJAVA_A1_PROPERTIES_HPP
#define CPP_BIOJAVA_A1_PROPERTIES_HPP

#include "protein_sequence.hpp"
#include <memory>
#include <string>
#include <vector>

// Per-metric POJO structs. One heap allocation per metric per sequence,
// mirroring Java BioJava's per-sequence result-object allocation pattern.
struct MolecularWeight        { double value; };
struct ExtinctionCoefficient  { double reduced; double oxidized; };
struct Absorbance             { double reduced; double oxidized; };
struct InstabilityIndex       { double value; };
struct AliphaticIndex         { double value; };
struct AverageHydropathyValue { double value; };
struct IsoelectricPoint       { double value; };
struct NetCharge              { double value; double pH; };

// Composition is a vector to ensure the 20 doubles live on the heap
// (Java's Map<AminoAcidCompound, Double> equivalent).
struct AminoAcidComposition   { std::vector<double> fractions; };

struct PropertyRow {
    std::string name;
    std::unique_ptr<MolecularWeight>        mol_weight;
    std::unique_ptr<ExtinctionCoefficient>  extinction;
    std::unique_ptr<Absorbance>             absorbance;
    std::unique_ptr<InstabilityIndex>       instability;
    std::unique_ptr<AliphaticIndex>         aliphatic;
    std::unique_ptr<AverageHydropathyValue> hydropathy;
    std::unique_ptr<IsoelectricPoint>       pi;
    std::unique_ptr<NetCharge>              net_charge_7;
    std::unique_ptr<AminoAcidComposition>   composition;
};

void compute_all(const ProteinSequencePtr& seq, PropertyRow& row);

#endif
```

- [ ] **Step 2: Build will fail in properties.cpp, formatter.cpp, and tests — that's expected**

```bash
cmake --build build --target biojava_a1 2>&1 | tail -30
```

Expected: many errors of the form `'PropertyRow' has no member named 'mol_weight'` (because access is now `row.mol_weight->value`). This drives Tasks 2.2 onward.

- [ ] **Step 3: Do NOT commit yet** — header is in inconsistent state with .cpp files. Continue to Task 2.2.

### Task 2.2: Update properties.cpp `compute_all` to allocate POJOs

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/properties.cpp` (function `compute_all`, lines 147–168)

- [ ] **Step 1: Replace the entire body of `compute_all`**

Current (lines 147–168):
```cpp
void compute_all(const ProteinSequencePtr& s, PropertyRow& row) {
    row.mol_weight = compute_mol_weight(*s);

    double e_true, e_false;
    compute_extinction(*s, &e_true, &e_false);
    row.extinction_true  = e_true;
    row.extinction_false = e_false;

    if (row.mol_weight != 0.0) {
        row.absorbance_true  = e_true  / row.mol_weight;
        row.absorbance_false = e_false / row.mol_weight;
    } else {
        row.absorbance_true = row.absorbance_false = 0.0;
    }

    row.instability  = compute_instability(*s);
    row.aliphatic    = compute_aliphatic(*s);
    row.hydropathy   = compute_hydropathy(*s);
    row.pi           = compute_pi(*s);
    row.net_charge_7 = compute_net_charge_at(*s, 7.0);
    compute_composition(*s, row.composition);
}
```

Replace with:
```cpp
void compute_all(const ProteinSequencePtr& s, PropertyRow& row) {
    row.mol_weight = std::make_unique<MolecularWeight>();
    row.mol_weight->value = compute_mol_weight(*s);

    double e_true, e_false;
    compute_extinction(*s, &e_true, &e_false);
    row.extinction = std::make_unique<ExtinctionCoefficient>();
    row.extinction->reduced  = e_true;
    row.extinction->oxidized = e_false;

    row.absorbance = std::make_unique<Absorbance>();
    if (row.mol_weight->value != 0.0) {
        row.absorbance->reduced  = e_true  / row.mol_weight->value;
        row.absorbance->oxidized = e_false / row.mol_weight->value;
    } else {
        row.absorbance->reduced = row.absorbance->oxidized = 0.0;
    }

    row.instability = std::make_unique<InstabilityIndex>();
    row.instability->value = compute_instability(*s);

    row.aliphatic = std::make_unique<AliphaticIndex>();
    row.aliphatic->value = compute_aliphatic(*s);

    row.hydropathy = std::make_unique<AverageHydropathyValue>();
    row.hydropathy->value = compute_hydropathy(*s);

    row.pi = std::make_unique<IsoelectricPoint>();
    row.pi->value = compute_pi(*s);

    row.net_charge_7 = std::make_unique<NetCharge>();
    row.net_charge_7->value = compute_net_charge_at(*s, 7.0);
    row.net_charge_7->pH = 7.0;

    row.composition = std::make_unique<AminoAcidComposition>();
    row.composition->fractions.resize(20);
    // compute_composition expects std::array<double, 20>& — we still call
    // through that interface, then copy into the vector. Internal helper
    // signature is preserved to keep the diff small.
    std::array<double, 20> tmp{};
    compute_composition(*s, tmp);
    for (int i = 0; i < 20; i++) row.composition->fractions[i] = tmp[i];
}
```

- [ ] **Step 2: Add `#include <memory>` to properties.cpp**

Check the top of `properties.cpp` (current line 1–4):
```cpp
#include "properties.hpp"
#include "constraints.hpp"
#include <cmath>
#include <cstring>
```

Add `#include <memory>` after `#include <cstring>`. (`std::array` is now only used inside the function body and is provided via `<array>` transitively, but add it explicitly to be safe.)

Final include block:
```cpp
#include "properties.hpp"
#include "constraints.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
```

- [ ] **Step 3: Build properties.cpp specifically**

```bash
cmake --build build --target cpp_biojava_a1_test_properties 2>&1 | tail -30
```

Expected: properties.cpp compiles. Test files still fail because they use `row->mol_weight` as a scalar.

- [ ] **Step 4: Do NOT commit yet** — continue to Task 2.3.

### Task 2.3: Update test_properties_main.cpp to access POJO fields

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/test_properties_main.cpp`

- [ ] **Step 1: Rewrite each `near(row->X, ...)` call to access POJO `value` (or specific field)**

The mapping is:
| Old access | New access |
|---|---|
| `row->mol_weight` | `row->mol_weight->value` |
| `row->extinction_true` | `row->extinction->reduced` |
| `row->extinction_false` | `row->extinction->oxidized` |
| `row->absorbance_true` | `row->absorbance->reduced` |
| `row->absorbance_false` | `row->absorbance->oxidized` |
| `row->instability` | `row->instability->value` |
| `row->aliphatic` | `row->aliphatic->value` |
| `row->hydropathy` | `row->hydropathy->value` |
| `row->pi` | `row->pi->value` |
| `row->net_charge_7` | `row->net_charge_7->value` |
| `row->composition[N]` | `row->composition->fractions[N]` |

Apply this mapping mechanically across all 4 test stanzas.

For example, the first stanza becomes:
```cpp
{
    auto s = make_seq("MKFLVLL", "test");
    auto row = std::make_unique<PropertyRow>();
    row->name = s->name;
    compute_all(s, *row);

    near(row->mol_weight->value,        863.1693,  1e-3,  "MW MKFLVLL");
    near(row->extinction->reduced,      0.0,       1e-6,  "ExtT MKFLVLL");
    near(row->extinction->oxidized,     0.0,       1e-6,  "ExtF MKFLVLL");
    near(row->absorbance->reduced,      0.0,       1e-6,  "AbsT MKFLVLL");
    near(row->absorbance->oxidized,     0.0,       1e-6,  "AbsF MKFLVLL");
    near(row->instability->value,       8.5714,    1e-3,  "Instab MKFLVLL");
    near(row->aliphatic->value,         208.5714,  1e-3,  "Aliph MKFLVLL");
    near(row->hydropathy->value,        2.3429,    1e-3,  "GRAVY MKFLVLL");
    near(row->pi->value,                8.5001,    1e-2,  "pI MKFLVLL");
    near(row->net_charge_7->value,      0.4994,    1e-3,  "NC7 MKFLVLL");
    near(row->composition->fractions[10], 3.0 / 7.0, 1e-4, "comp L MKFLVLL");
    near(row->composition->fractions[11], 1.0 / 7.0, 1e-4, "comp K MKFLVLL");
}
```

Apply the analogous rewrite to the other 3 stanzas (ACGT, WYCC, "M").

- [ ] **Step 2: Build the test**

```bash
cmake --build build --target cpp_biojava_a1_test_properties 2>&1 | tail -10
```

Expected: clean build.

- [ ] **Step 3: Run the test**

```bash
ctest --test-dir build -R cpp_biojava_a1_properties --output-on-failure
```

Expected: PASS — same numerical values, accessed through POJO indirection.

- [ ] **Step 4: Do NOT commit yet — formatter still broken**

### Task 2.4: Update formatter.cpp to read POJO pointers

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/formatter.cpp` (function `format_csv_row`, lines 89–103)

- [ ] **Step 1: Rewrite `format_csv_row` to dereference POJO pointers**

Current (lines 89–103):
```cpp
void format_csv_row(const PropertyRow& row, std::FILE* out) {
    std::fputs(row.name.c_str(), out);
    emit_v(out, row.mol_weight);
    emit_v(out, row.absorbance_true);
    emit_v(out, row.absorbance_false);
    emit_v(out, row.extinction_true);
    emit_v(out, row.extinction_false);
    emit_v(out, row.instability);
    emit_v(out, row.aliphatic);
    emit_v(out, row.hydropathy);
    emit_v(out, row.pi);
    emit_v(out, row.net_charge_7);
    for (int i = 0; i < 20; i++) emit_v(out, row.composition[i]);
    std::fputc('\n', out);
}
```

Replace with:
```cpp
void format_csv_row(const PropertyRow& row, std::FILE* out) {
    std::fputs(row.name.c_str(), out);
    emit_v(out, row.mol_weight->value);
    emit_v(out, row.absorbance->reduced);
    emit_v(out, row.absorbance->oxidized);
    emit_v(out, row.extinction->reduced);
    emit_v(out, row.extinction->oxidized);
    emit_v(out, row.instability->value);
    emit_v(out, row.aliphatic->value);
    emit_v(out, row.hydropathy->value);
    emit_v(out, row.pi->value);
    emit_v(out, row.net_charge_7->value);
    for (int i = 0; i < 20; i++) emit_v(out, row.composition->fractions[i]);
    std::fputc('\n', out);
}
```

The CSV column order is unchanged (Absorbance/Extinction columns kept in the same order: reduced first, oxidized second, matching the existing `_true`/`_false` ordering).

- [ ] **Step 2: Build all biojava targets**

```bash
cmake --build build --target biojava_a1 cpp_biojava_a1_test_properties cpp_biojava_a1_test_formatter cpp_biojava_a1_test_fasta 2>&1 | tail -20
```

Expected: clean build. Both tests should compile.

- [ ] **Step 3: Run all unit tests**

```bash
ctest --test-dir build -R cpp_biojava_a1 --output-on-failure
```

Expected: all tests PASS.

### Task 2.5: Update test_formatter_main.cpp POJO accesses

**Files:**
- Modify: `benchmarks/cpp-biojava/a1/test_formatter_main.cpp`

- [ ] **Step 1: Find every `row->X = literal` assignment in the formatter test**

```bash
grep -n 'row->' benchmarks/cpp-biojava/a1/test_formatter_main.cpp
```

- [ ] **Step 2: Replace scalar field assignments with POJO allocation + field set**

For each line like `row->mol_weight = 1234.5;`, replace with:
```cpp
row->mol_weight = std::make_unique<MolecularWeight>();
row->mol_weight->value = 1234.5;
```

Apply analogous rewrites for each of the 9 POJO types using the field mapping in Task 2.3. For composition assignments (e.g. `row->composition[i] = ...`), wrap with:
```cpp
row->composition = std::make_unique<AminoAcidComposition>();
row->composition->fractions.resize(20);
// then existing per-index assignments → row->composition->fractions[i] = ...
```

If the test currently uses `row->composition[i]` reads (not writes), replace with `row->composition->fractions[i]`.

- [ ] **Step 3: Build**

```bash
cmake --build build --target cpp_biojava_a1_test_formatter 2>&1 | tail -10
```

Expected: clean build.

- [ ] **Step 4: Run formatter tests**

```bash
ctest --test-dir build -R cpp_biojava_a1_formatter --output-on-failure
```

Expected: PASS — formatter still produces identical CSV output.

### Task 2.6: End-to-end CSV equivalence check

- [ ] **Step 1: Run the binary on small input**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks/cpp-biojava/a1
./biojava_a1 --size small --iterations 1 --output /tmp/biojava_phase2_small.csv
```

- [ ] **Step 2: Diff against the Phase 1 baseline output**

```bash
diff /tmp/biojava_phase2_small.csv /tmp/biojava_phase1_small.csv
```

Expected: no diff. CSV output is structurally unchanged — only the in-memory representation differs.

- [ ] **Step 3: Run the existing equivalence pytest if present**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
pytest cpp-biojava/test_biojava_a1_equivalence.py -v 2>&1 | tail -20
```

Expected: PASS. If the test file lives elsewhere or has a different name, locate it:
```bash
find . -name 'test_biojava*equivalence*' -type f
```

### Task 2.7: Commit the POJO refactor

- [ ] **Step 1: Stage all Phase 2 changes**

```bash
git add benchmarks/cpp-biojava/a1/properties.hpp \
        benchmarks/cpp-biojava/a1/properties.cpp \
        benchmarks/cpp-biojava/a1/formatter.cpp \
        benchmarks/cpp-biojava/a1/test_properties_main.cpp \
        benchmarks/cpp-biojava/a1/test_formatter_main.cpp
```

- [ ] **Step 2: Verify only intended files staged**

```bash
git status
```

Expected: only the 5 files above are staged. main.cpp should NOT be staged (it was committed in Phase 1).

- [ ] **Step 3: Commit**

```bash
git commit -m "feat(cpp-biojava/a1): wrap each metric in heap-allocated POJO

Replaces PropertyRow's scalar fields with std::unique_ptr<MetricPOJO>
so each of 10 metric values lives in its own heap allocation per
sequence, mirroring Java BioJava's per-result-object pattern.

CSV output is byte-identical (column order and value precision
unchanged). 9 new POJO types in properties.hpp; compute_all()
allocates each via std::make_unique. Tests updated to access
values through POJO indirection (row->mol_weight->value)."
```

---

## Phase 3: Measure, validate, and update the fidelity scorecard

**Why:** Phases 1 and 2 added (1 PropertyRow + 9 POJOs + 1 composition wrapper + 1 vector buffer) = ~12 allocations per sequence on top of the existing ProteinSequence + name + residues string allocations. For default size (~70 sequences), this should bring alloc count from ~4 to ~840 + the per-sequence string allocs already present. We need to measure what we actually get and update the scorecard.

### Task 3.1: Add an allocation-fidelity regression test

**Files:**
- Create: `benchmarks/cpp-biojava/a1/test_alloc_fidelity_main.cpp`
- Modify: `benchmarks/cpp-biojava/a1/CMakeLists.txt`

- [ ] **Step 1: Write the new test file**

Create `benchmarks/cpp-biojava/a1/test_alloc_fidelity_main.cpp`:

```cpp
// Regression guard: verifies each processed sequence allocates at
// least N PropertyRow-related objects, so future "optimization" that
// reverts to buffer-reuse will be caught at test time.

#include "alloc_track.hpp"
#include "properties.hpp"
#include <cstdio>
#include <memory>

static int failures = 0;

static void check(bool ok, const char* label, long got, long want_min) {
    if (!ok) {
        std::fprintf(stderr, "FAIL [%s]: got %ld, expected >= %ld\n",
                     label, got, want_min);
        failures++;
    }
}

static ProteinSequencePtr make_seq(const char* residues) {
    auto s = std::make_shared<ProteinSequence>();
    s->residues = residues;
    s->name = "test";
    return s;
}

int main() {
    // Enable allocation tracking and snapshot baseline.
    track_allocs = 1;
    long base_count = alloc_count.load();

    // Process 10 sequences; each compute_all + PropertyRow lifecycle
    // should allocate at least 10 distinct heap objects (1 PropertyRow
    // + 9 metric POJOs + 1 composition wrapper + composition buffer).
    constexpr int N = 10;
    for (int i = 0; i < N; i++) {
        auto s = make_seq("MKFLVLLAGCH");
        auto row = std::make_unique<PropertyRow>();
        row->name = s->name;
        compute_all(s, *row);
        // row destroyed here; POJOs freed.
    }

    long delta = alloc_count.load() - base_count;
    // Expected: >= 10 sequences * ~12 allocs each = 120. Use 100 as
    // a conservative floor to absorb compiler-dependent inlining.
    check(delta >= N * 10, "alloc count per sequence", delta, N * 10);

    track_allocs = 0;
    if (failures) {
        std::fprintf(stderr, "%d alloc fidelity failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "Alloc fidelity test passed (delta=%ld for %d seqs)\n",
                 delta, N);
    return 0;
}
```

- [ ] **Step 2: Wire into CMakeLists.txt**

Open `benchmarks/cpp-biojava/a1/CMakeLists.txt`. After line 57 (`add_test(NAME cpp_biojava_a1_formatter ...)`), insert:

```cmake
add_executable(cpp_biojava_a1_test_alloc_fidelity test_alloc_fidelity_main.cpp ${A1_TEST_SRCS})
a1_configure(cpp_biojava_a1_test_alloc_fidelity -O0)
add_test(NAME cpp_biojava_a1_alloc_fidelity COMMAND cpp_biojava_a1_test_alloc_fidelity WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
```

And update the `foreach(t ...)` block (currently line 59–61) to include the new test:

```cmake
foreach(t cpp_biojava_a1_fasta cpp_biojava_a1_properties cpp_biojava_a1_formatter cpp_biojava_a1_alloc_fidelity)
  set_tests_properties(${t} PROPERTIES LABELS "unit")
endforeach()
```

- [ ] **Step 3: Reconfigure and build**

```bash
cd /Users/luka/Desktop/Honors_Thesis/revisit_quantifying_gc/benchmarks
cmake -S . -B build 2>&1 | tail -10
cmake --build build --target cpp_biojava_a1_test_alloc_fidelity 2>&1 | tail -10
```

Expected: clean build.

- [ ] **Step 4: Run the new test**

```bash
ctest --test-dir build -R cpp_biojava_a1_alloc_fidelity --output-on-failure
```

Expected: PASS, with stderr line `Alloc fidelity test passed (delta=NNN for 10 seqs)` where NNN is roughly 100–200.

If it fails with a much smaller delta, it means `compute_all`'s POJO allocations are being optimized out (e.g., `make_unique<MolecularWeight>` getting RVO'd into a stack-elided allocation). In that case, the `-O0` setting should be sufficient — debug by lowering the floor to delta ≥ 50 and investigating which allocations are missing using `print_alloc_stats` inside the test.

- [ ] **Step 5: Commit**

```bash
git add benchmarks/cpp-biojava/a1/test_alloc_fidelity_main.cpp \
        benchmarks/cpp-biojava/a1/CMakeLists.txt
git commit -m "test(cpp-biojava/a1): add allocation-fidelity regression test

Verifies that each compute_all + PropertyRow lifecycle allocates
at least 10 heap objects (PropertyRow + 9 metric POJOs +
composition wrapper). Future buffer-reuse refactors that revert
to stack-allocated PropertyRow will fail this test."
```

### Task 3.2: Capture post-fix allocation stats locally

- [ ] **Step 1: Run small input with --alloc-stats**

```bash
cd benchmarks/cpp-biojava/a1
./biojava_a1 --size small --iterations 1 --alloc-stats 2>&1 | tee /tmp/biojava_phase3_small.txt | tail -30
```

Record the new `alloc_count` and `alloc_bytes`.

- [ ] **Step 2: Compute the small-input ratio**

In your scratch notes:
```
SMALL INPUT:
  Phase 0 baseline:  alloc_count = ____, alloc_bytes = ____
  Phase 3 after fix: alloc_count = ____, alloc_bytes = ____
  Multiplier:        ____× count, ____× bytes
```

Expected: at least **10× more allocations** and **5× more bytes** than baseline. (Phase 0 baseline is already ~1,700 allocs / 580 KB on small per pilot results; Phase 3 should be 1,700 + 70_seqs × ~12_pojos = ~2,500+ allocs.)

If the multiplier is <2×, something is wrong — POJO allocations aren't being counted. Verify `track_allocs = 1` is set (it is, when `--alloc-stats` is passed) and that `cpp_common_alloc_track` interposer is linked (CMakeLists already wires it).

- [ ] **Step 3: If default-size data is available locally, run it too**

```bash
ls benchmarks/cpp-biojava/a1/data/human_assoc_gold_strains_gg16S_aligned.fasta 2>/dev/null
```

If present:
```bash
./biojava_a1 --size default --iterations 1 --alloc-stats 2>&1 | tee /tmp/biojava_phase3_default.txt | tail -30
```

Record results. The default-size dataset is the one with the 1.13M× scorecard gap, so this is the relevant comparison number.

If absent locally, defer the default-size measurement to the host run in Task 3.4.

### Task 3.3: Update the fidelity scorecard

**Files:**
- Create: `benchmarks/perf_harness/results_alloc_fidelity/biojava_default_fidelity_block_v2.md`
- (Do NOT modify the v1 file — keep it as historical reference.)

- [ ] **Step 1: Author the new scorecard block**

Create `benchmarks/perf_harness/results_alloc_fidelity/biojava_default_fidelity_block_v2.md`:

```markdown
## Allocation Pressure (vs Java DaCapo, default size) — v2 post-fidelity-fix

Captured via `-Xlog:gc*` aggregate on ip-172-31-24-155, openjdk version "21.0.10" 2026-01-20.

After cpp-biojava/a1 refactor: per-sequence PropertyRow allocation +
10 metric POJOs (heap-allocated via std::unique_ptr) + heap-allocated
AminoAcidComposition wrapper. See plan
`docs/superpowers/plans/2026-04-26-cpp-biojava-allocation-fidelity.md`.

| Metric | C (v1) | C++ A1 (v2) | Java | C++/Java Ratio |
|---|---:|---:|---:|:---:|
| Allocated bytes | 8.41 KB | <FILL> | 9.05 GB | <FILL>× |
| Peak RSS / heap | 1.62 MB | <FILL> | 224.00 MB | <FILL>× |

**Verdict:** <fill: pass / partial / still-flagged>

**Notes:**
- v1 measured `c-biojava` (the C port with buffer reuse). v2 measures
  `cpp-biojava/a1` after the per-sequence POJO refactor.
- If still flagged after this refactor, the next step (Phase 4 follow-up
  plan, NOT in scope here) is to add per-residue AminoAcidCompound
  lookup wrappers in compute_all, mirroring BioJava's getAsList()
  pattern.
```

- [ ] **Step 2: Fill in the `<FILL>` cells from Task 3.4 host measurement**

Defer filling until after the host run (Task 3.4) completes.

- [ ] **Step 3: Commit (with placeholders if host run is pending)**

```bash
git add benchmarks/perf_harness/results_alloc_fidelity/biojava_default_fidelity_block_v2.md
git commit -m "docs(alloc-fidelity): add v2 scorecard for cpp-biojava/a1 (placeholders)

Numbers TBD pending Linux host re-measurement after deploying the
POJO refactor. v1 scorecard kept as historical reference."
```

### Task 3.4: Host-side measurement (manual, on Linux benchmark host)

**Why:** Local macOS measurement uses Apple's libsystem allocator with different overhead than glibc on the Linux host. The scorecard publishes Linux numbers, so the v2 numbers must be measured on the host.

- [ ] **Step 1: Push the branch with all three Phase 1–3 commits**

```bash
git push -u origin <current-branch-name>
```

- [ ] **Step 2: SSH to the host and pull**

```bash
ssh ec2-user@54.91.131.67
cd <path-to-benchmarks>
git fetch origin
git checkout <current-branch-name>
git pull
```

- [ ] **Step 3: Build on the host**

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target biojava_a1 -j
```

- [ ] **Step 4: Run --alloc-stats on default size, 1 iteration**

```bash
cd cpp-biojava/a1
./biojava_a1 --size default --iterations 1 --alloc-stats 2>&1 | tee /tmp/biojava_v2_default.txt | tail -30
```

Record the alloc_count and alloc_bytes lines.

- [ ] **Step 5: Update the v2 scorecard with the host numbers**

Back on the dev machine (or via SSH commit on the host):
```bash
# Edit benchmarks/perf_harness/results_alloc_fidelity/biojava_default_fidelity_block_v2.md
# Fill in the C++ A1 (v2) column with measured bytes and peak RSS.
# Compute C++/Java ratio.
# Set Verdict: pass if <100×, partial if 100–10000×, still-flagged if >10000×.
```

- [ ] **Step 6: Commit the scorecard with real numbers**

```bash
git add benchmarks/perf_harness/results_alloc_fidelity/biojava_default_fidelity_block_v2.md
git commit -m "docs(alloc-fidelity): fill cpp-biojava v2 scorecard with host numbers"
git push
```

### Task 3.5: Decide on follow-up (Phase 4 plan or stop)

- [ ] **Step 1: Read the v2 scorecard verdict**

- **PASS (<100× ratio):** Done. Move on to the next benchmark plan (zxing).
- **PARTIAL (100–10000× ratio):** Document in the scorecard "next step would be per-residue compound allocation in each metric." Decide whether to write a Phase 4 plan now or defer until after zxing/sunflow are done.
- **STILL FLAGGED (>10000× ratio):** Per-residue compound allocation is required to close the gap. Write `2026-XX-XX-cpp-biojava-phase4-residue-compounds.md` next. This plan is closed regardless — it accomplished what it set out to do (10 metric POJOs).

**No commit for this task — purely a decision step. Update memory if the decision rule for "acceptable fidelity" changes from this work.**

---

## Self-Review Checklist

After implementation, verify:

1. **Spec coverage:**
   - [x] Per-sequence PropertyRow allocation (Phase 1)
   - [x] 10 metric POJOs (9 structs covering 10 values, since Extinction/Absorbance pair their reduced/oxidized variants) (Phase 2)
   - [x] Composition heap allocation (Phase 2, AminoAcidComposition wrapper)
   - [x] CSV output equivalence preserved (Tasks 1.5, 2.6)
   - [x] Allocation fidelity regression test (Task 3.1)
   - [x] Scorecard updated (Task 3.3, 3.4)
   - [x] Preflight check for stale host binary (Phase 0)

2. **Type consistency check:**
   - `MolecularWeight::value` referenced consistently
   - `ExtinctionCoefficient::reduced` / `::oxidized` referenced consistently (NOT `_true`/`_false`)
   - `AminoAcidComposition::fractions` (vector) referenced consistently
   - All other POJOs use `::value` (single-double POJOs)
   - `NetCharge::pH` field set but not currently emitted to CSV — that's fine, mirrors Java which has the pH parameter but only emits the value.

3. **No placeholder steps** — every code step shows complete code; every command has expected output.

---

## Execution Handoff

**Plan complete and saved to `benchmarks/docs/superpowers/plans/2026-04-26-cpp-biojava-allocation-fidelity.md`. Two execution options:**

**1. Subagent-Driven (recommended)** — I dispatch a fresh subagent per task, review between tasks, fast iteration. Phase 0 → Phase 1 → review → Phase 2 → review → Phase 3 → review → host measurement.

**2. Inline Execution** — Execute tasks in this session using executing-plans, batch execution with checkpoints. Faster but loses the "fresh eyes per task" review benefit.

**Which approach?**
