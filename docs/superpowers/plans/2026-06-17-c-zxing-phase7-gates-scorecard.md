# c-zxing Phase 7: Gate Verification, Docs & Scorecard Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Lock in full default parity: run all four gates green together, update fidelity docs and the scorecard, enable `default` size in the harness, and record measured C results so the paper can cite c-zxing at default size.

**Architecture:** No new decode logic. This phase verifies the combined gate state is reproducible, then propagates the "small + default" status into every place the paper reads from. Truth = the four gate commands from spec §4.7.

**Tech Stack:** C11, `make test-fidelity`, `verify_digest.sh`, `validate_per_image.py`, perf harness (`perf_harness/`), YAML config.

Spec: §4.7, §5 Phase 7. Prereq: Phase 6 complete (default 0 mismatches, both digests pass).

---

### Task 1: Run all four gates in one pass and prove reproducibility

**Files:** Modify `c-zxing/Makefile` (make `test-fidelity` cover digests + per-image at both sizes if it doesn't already)

- [ ] **Step 1: Inspect the current target**

Run: `sed -n '141,160p' benchmarks/c-zxing/Makefile`
Expected: shows the existing `test-fidelity` recipe. Ensure it runs, in order: small digest, default digest, small per-image, default per-image — and that it *fails* the build (non-zero exit) on any mismatch, rather than the current `|| echo` soft-warn at lines 147-148.

- [ ] **Step 2: Harden the target to fail on mismatch**

Edit the recipe so per-image checks propagate failure:
```make
test-fidelity: $(TARGET)
	@bash tools/verify_digest.sh -s small
	@bash tools/verify_digest.sh -s default
	@./zxing -s small   --emit-oracle-tsv /tmp/c_small_fid.tsv   >/dev/null
	@./zxing -s default --emit-oracle-tsv /tmp/c_default_fid.tsv >/dev/null
	@python3 tools/validate_per_image.py --java golden/small-oracle.tsv   --c /tmp/c_small_fid.tsv
	@python3 tools/validate_per_image.py --java golden/default-oracle.tsv --c /tmp/c_default_fid.tsv
	@echo "ALL ZXING FIDELITY GATES PASS"
```

- [ ] **Step 3: Run it three times for reproducibility**

Run:
```bash
cd benchmarks/c-zxing
for i in 1 2 3; do make test-fidelity >/tmp/fid_$i.txt 2>&1 || { echo "RUN $i FAILED"; cat /tmp/fid_$i.txt; break; }; done
diff /tmp/fid_1.txt /tmp/fid_2.txt && diff /tmp/fid_2.txt /tmp/fid_3.txt && echo "REPRODUCIBLE"
```
Expected: `ALL ZXING FIDELITY GATES PASS` each run; `REPRODUCIBLE`.

- [ ] **Step 4: Commit**
```bash
git add c-zxing/Makefile
git commit -m "test(zxing): test-fidelity fails build on any gate mismatch"
```

---

### Task 2: Update FIDELITY.md to "small + default"

**Files:** Modify `c-zxing/FIDELITY.md`

- [ ] **Step 1: Rewrite the status block**

Replace the `## Status` section with:
```markdown
## Status: INCLUDED at small AND default (full per-image parity)

Per-image outcome parity with ZXing Java 3.5.2 on all 22 small images and all
1254 default images (0 mismatches across MISSING_DECODE / FALSE_POSITIVE /
WRONG_FORMAT / WRONG_TEXT). Both DaCapo digests reproduce:
- small:   `04f4a7b47096581eb50cee952eef21eacf609a22`
- default: `4d8f1787b6f99db19a391449fe5284ffc7a75541`

Verify: `make test-fidelity`. Binarizer byte-fidelity: `make test-binarizer`.

### Port-reference policy
Behavioral truth is ZXing Java 3.5.2 (bundled jar). zxing-cpp was consulted
as a structural guide only for Aztec/MaxiCode geometry and the binarizer;
every decoder is validated against the Java-3.5.2 oracle, not zxing-cpp.
```
Keep the existing allocation-pressure table; add a note that allocation
*outcome* is unchanged by the parity work (decode parity ≠ allocation parity).

- [ ] **Step 2: Commit**
```bash
git add c-zxing/FIDELITY.md
git commit -m "docs(zxing): FIDELITY.md status -> small + default parity"
```

---

### Task 3: Update the cross-benchmark scorecard and validity TODO

**Files:** Modify `benchmarks/C_BENCHMARKS.md`, `benchmarks/docs/benchmark-fidelity-scorecard.md` (if present), `TODO_BENCHMARK_VALIDITY.md`

- [ ] **Step 1: Find the zxing rows**

Run:
```bash
cd benchmarks
grep -rn "zxing" C_BENCHMARKS.md docs/ ../TODO_BENCHMARK_VALIDITY.md 2>/dev/null
```
Expected: lists every line claiming "small only" / "44% vs 76%" / "SMALL ONLY".

- [ ] **Step 2: Update each** to "small + default, full per-image parity, both digests pass." In `C_BENCHMARKS.md:173` change the `22/22` note to include default. In `TODO_BENCHMARK_VALIDITY.md` `### c-zxing`, replace the "Valid at small only" status with the achieved-default status and tick the closed mismatch classes.

- [ ] **Step 3: Tag the harness entry** — set the c-zxing benchmark tag to `faithful` + `default-valid` (per the cross-cutting tag scheme in `TODO_BENCHMARK_VALIDITY.md`).

- [ ] **Step 4: Commit**
```bash
git add C_BENCHMARKS.md docs/ ../TODO_BENCHMARK_VALIDITY.md
git commit -m "docs: mark c-zxing small+default valid across scorecard/TODO"
```

---

### Task 4: Enable default size in the perf harness

**Files:** Modify `benchmarks/perf_harness/benchmarks.yaml` (or the zxing entry wherever sizes are declared)

- [ ] **Step 1: Locate the zxing harness entry**

Run: `grep -rn "zxing" benchmarks/perf_harness/*.yaml benchmarks/perf_harness/**/*.yaml 2>/dev/null`
Expected: the zxing benchmark definition with its allowed sizes.

- [ ] **Step 2: Add `default`** to zxing's size list (and confirm `large` remains out of scope — there is no `large` zxing corpus in DaCapo; document if the harness expects one).

- [ ] **Step 3: Dry-run the harness for zxing default**

Run:
```bash
cd benchmarks
python3 -m perf_harness.run_harness --size default --trials 1 --benchmarks zxing --dry-run
```
Expected: dry-run plans a default-size zxing run with no config error.

- [ ] **Step 4: Commit**
```bash
git add perf_harness/benchmarks.yaml
git commit -m "feat(harness): enable default size for zxing now that parity holds"
```

---

### Task 5: Measure and record default-size C results

**Files:** Update the results table referenced by the paper (scorecard "Validated Default-Size Results").

- [ ] **Step 1: Run the real measurement** (on the Linux perf host, not macOS dev box):
```bash
cd benchmarks
python3 -m perf_harness.run_harness \
  --size default --trials 10 \
  --java-configs g1,parallel,zgc,serial \
  --c-allocators glibc,mimalloc,jemalloc \
  --opt-levels O2 --benchmarks zxing
python3 -m perf_harness.aggregate perf_harness/results/<timestamp>
```
Expected: aggregated wall_seconds + peak RSS for C (per allocator) and Java (per collector) at default size.

- [ ] **Step 2: Record the comparison row** in the paper's results table with the default-size zxing numbers and the validation evidence reference (`make test-fidelity` green, both digests).

- [ ] **Step 3: Commit**
```bash
git add benchmarks/docs/ benchmarks/results/ 2>/dev/null
git commit -m "docs(zxing): default-size measured results + validation evidence"
```

---

### Task 6: Final full-gate sign-off

- [ ] **Step 1: One clean end-to-end run**

Run:
```bash
cd benchmarks/c-zxing
make clean && make && make test-binarizer && make test-fidelity
```
Expected: binarizer subset byte-identical; `ALL ZXING FIDELITY GATES PASS`.

- [ ] **Step 2: Confirm spec gates A/B/C all satisfied** and note it in the design doc:

Append to `docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md`:
```markdown
## Status 2026-: COMPLETE — Gates A, B, C all pass at small + default.
```
Commit:
```bash
git add docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md
git commit -m "docs(zxing): mark default-parity design COMPLETE — all gates green"
```

---

## Phase 7 Exit Criteria

- `make test-binarizer` + `make test-fidelity` both green in one clean build.
- Both DaCapo digests reproduce; per-image 0 mismatches at small and default.
- FIDELITY.md, scorecard, C_BENCHMARKS.md, TODO_BENCHMARK_VALIDITY.md all say small + default.
- Harness runs zxing at default; measured results recorded for the paper.
