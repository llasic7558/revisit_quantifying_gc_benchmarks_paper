# cpp-biojava Pilot — Results and Decision

**Status:** **preliminary** — macOS single-trial numbers below as a placeholder. Replace with 5-trial Linux-host numbers from `cpp-biojava/run_pilot_sweep.sh` before drawing any conclusion.

**Related:**
- Spec: `docs/superpowers/specs/2026-04-22-cpp-biojava-pilot-design.md`
- Plan: `docs/superpowers/plans/2026-04-22-cpp-biojava-pilot.md`

## Correctness gate (already passed on macOS)

| Variant | small | default | large | determinism |
|---|---|---|---|---|
| cpp-biojava A1 | ✅ byte-identical vs Java | ✅ | ✅ | ✅ |
| cpp-biojava A3 | ✅ byte-identical vs Java | ✅ | ✅ | ✅ |

Both A1 and A3 reuse `c-biojava/golden/` and pass all four tests in
`test_biojava_{a1,a3}_equivalence.py`. No performance numbers would be
meaningful without this gate, so it's a blocker — and it passes.

## Preliminary timing (macOS, single trial, default size, NOT FOR PUBLICATION)

| Benchmark    | time (s, user) | Δ vs C | alloc_count (small) | alloc_bytes (small) |
|---|---:|---:|---:|---:|
| c-biojava    |          1.34  |   —   |      TBD            |       TBD            |
| cpp-biojava A1 |        1.25  | −7%   |      1,703          |      582,072         |
| cpp-biojava A3 |        1.81  | +35%  |      7,690          |    3,524,080         |

**Interpretation under the §9 decision rule (preliminary):**
- A1 ≈ C (within measurement noise).
- A3 > A1 by ~45% in wall time; alloc count is 4.5× higher.
- Matches **Outcome Y** from the spec: RC *per se* is free, class graph +
  virtual dispatch + interned-compound refcount traffic is what costs.

**Do not treat these numbers as final.** macOS dev-box timing is noisy, uses
the Apple libsystem allocator (not glibc), and is a single trial. The real
signal comes from the Linux host run.

## How to produce the final numbers

### On the Linux measurement host

```bash
# Push branch, then on the host:
cd benchmarks
bash cpp-biojava/run_pilot_sweep.sh
```

The script:
1. Runs the correctness gate (A1 + A3 byte-identical checks).
2. Primary sweep: `biojava, biojava-cpp-a1, biojava-cpp-a3`, 5 trials, default size.
3. Opt sensitivity sweep: A1/A3 at O0/O3, 5 trials, default size.
4. Aggregates into summary.txt.

Output lands under `perf_harness/results/cpp_pilot_primary/<timestamp>/` and
`perf_harness/results/cpp_pilot_opt/<timestamp>/`.

### Apply the decision gate

Open the summary.txt files and fill in this table:

| Variant       | median time (s) | stddev | Δ vs c-biojava | Mann-Whitney U p |
|---|---:|---:|---:|---:|
| c-biojava        |  |  |  0% | — |
| cpp-biojava A1 |  |  |     |   |
| cpp-biojava A3 |  |  |     |   |

| Variant       | peak RSS (MB) | alloc_count | alloc_bytes | T1↔T3 drift |
|---|---:|---:|---:|---:|
| c-biojava        |  |  |  | n/a |
| cpp-biojava A1 |  |  |  |     |
| cpp-biojava A3 |  |  |  |     |

| Variant       | O0 (s) | O2 (s) | O3 (s) | compiler-hide ratio O0/O2 |
|---|---:|---:|---:|---:|
| cpp-biojava A1 |  |  |  |  |
| cpp-biojava A3 |  |  |  |  |

### Classify the outcome (from spec §9)

- **Outcome X** — A1 ≈ A3 ≈ C (all deltas within 10% time, p ≥ 0.05).
  → Do **not** extend C++ variants to the other 6 benchmarks on biojava
  alone. Test c-lusearch next (2.2M allocs at default — heavy churn).

- **Outcome Y** — A1 ≈ C, A3 >> C.
  → **Extend A3** to c-lusearch and c-luindex. Publish A3 as the third
  row. The A1↔A3 delta bounds the "algorithmic-choice confounder"
  in A1. *(Preliminary macOS data points this way.)*

- **Outcome Z** — A1 >> C, A3 ≥ A1.
  → Extend **A1** to all 7 benchmarks (tractable path). Do A3 on
  lusearch only as a sidebar.

### Document the decision

Fill in the "Decision" section below with the classification, the
specific numbers that drove it, and the recommended next step.

## Decision (to be filled in after Linux sweep)

**Outcome:** _TBD_

**Evidence:**
- A1 vs C: _TBD_
- A3 vs C: _TBD_
- A3 vs A1: _TBD_

**Optimization sensitivity:**
- A1 O0/O2 ratio: _TBD_ (tells us how much the compiler elides shared_ptr ops)
- A3 O0/O2 ratio: _TBD_ (tells us how much of the class-graph cost survives)

**Recommended next step:** _TBD_
