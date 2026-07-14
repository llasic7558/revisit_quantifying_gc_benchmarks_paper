# c-zxing Phase 1: Output & Determinism Hardening Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Lock c-zxing's stdout/stderr bytes and file-traversal order so the DaCapo digest is reproducible and attributable, *before* any decoder work changes the decode count.

**Architecture:** Empirically derive the exact summary-line bytes from the already-passing `-s small` digest (do NOT assume the design's `\n\n` claim — verify it), audit all `stderr` writes to empty, and confirm traversal order matches Java's `Files.walk().sorted()`. No decode-count change happens in this phase; Gate A's *default* digest is still expected to FAIL at the end (it closes only after Phases 2–6).

**Tech Stack:** C11, `make`, DaCapo `org.dacapo.harness.FileDigest`, Python 3 (`tools/validate_per_image.py`).

Spec: `docs/superpowers/specs/2026-04-16-c-zxing-default-parity-design.md` §4 (Revision 2026-06-17, Phase 1).

---

### Task 1: Capture the authoritative reference bytes from the passing small digest

The design (§4.4) claims default stdout must end in `\n\n`. But the current code (`zxing.c:294`) emits a single trailing `\n`, and the baseline report says `-s small` digest *already passes*. These can't both be true. Resolve empirically before changing anything.

**Files:**
- Inspect: `c-zxing/zxing.c:293-296`
- Inspect: `c-zxing/tools/verify_digest.sh`

- [ ] **Step 1: Run the small digest check and capture exact bytes**

Run:
```bash
cd benchmarks/c-zxing
make
./zxing -s small > /tmp/zx_small.out 2> /tmp/zx_small.err
xxd /tmp/zx_small.out | tail -5
echo "--- stderr size:"; wc -c /tmp/zx_small.err
bash tools/verify_digest.sh -s small 2>&1 | tail -5 || true
```
Expected: `verify_digest.sh` reports the small digest MATCHES `04f4a7b47096581eb50cee952eef21eacf609a22`. Record from `xxd` whether the final bytes are `...0a` (one LF) or `...0a 0a` (two LF). **This observed byte pattern is the source of truth for Task 2**, overriding the spec's assumption.

- [ ] **Step 2: Record the finding in the plan**

Append to `c-zxing/golden/baseline-report-phase0.md` under a new `## Phase 1 findings` heading: the exact trailing-byte pattern of the passing small output, and the conclusion "summary line format that produces the passing small digest is: `<observed>`". Commit.

```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): record empirical small-digest byte format for Phase 1"
```

---

### Task 2: Make the summary-line emission match the verified format exactly and unconditionally for preset sizes

The current guard is `if (total > 1)`. For preset sizes (`-s small|default`) with `iterations==1`, the summary must be emitted with the exact byte format verified in Task 1, and nothing else may be written to stdout.

**Files:**
- Modify: `c-zxing/zxing.c:293-299`

- [ ] **Step 1: Write a byte-level regression test**

Create `c-zxing/test_summary_bytes.sh`:
```bash
#!/usr/bin/env bash
# Asserts -s small stdout matches the byte format that produces the passing
# DaCapo digest, and stderr is empty.
set -euo pipefail
cd "$(dirname "$0")"
make >/dev/null
./zxing -s small >/tmp/zx_s.out 2>/tmp/zx_s.err
# Expected text body (decode count comes from the small oracle = 18/22):
EXPECT_BODY=$'\nDecoded 18 files out of 22 successfully (81%)\n'
# Trailing-newline count is whatever Task 1 verified. Default assumption: 1 LF.
# If Task 1 found 2 LF, change the line below to add a trailing $'\n'.
printf '%s' "$EXPECT_BODY" > /tmp/zx_expect.out
if ! cmp -s /tmp/zx_s.out /tmp/zx_expect.out; then
  echo "STDOUT MISMATCH:"; xxd /tmp/zx_s.out | tail -3
  echo "EXPECTED:";        xxd /tmp/zx_expect.out | tail -3
  exit 1
fi
[ -s /tmp/zx_s.err ] && { echo "STDERR NOT EMPTY:"; cat /tmp/zx_s.err; exit 1; }
echo "PASS: summary bytes + empty stderr"
```
(Set `EXPECT_BODY`'s trailing newline count to match Task 1's `xxd` finding. `18/22 = 81%` integer truncation.)

```bash
chmod +x c-zxing/test_summary_bytes.sh
```

- [ ] **Step 2: Run it to see current behavior**

Run: `bash c-zxing/test_summary_bytes.sh`
Expected: PASS if current single-`\n` already matches (likely, since small digest passes). If it FAILS, the message shows the exact byte delta to fix in Step 3.

- [ ] **Step 3: Make the emission explicit for preset + single iteration**

Replace `c-zxing/zxing.c:293-296`:
```c
        if (total > 1) {
            printf("\nDecoded %d files out of %d successfully (%d%%)\n",
                   decoded, total, total > 0 ? decoded * 100 / total : 0);
        }
```
with (keep the trailing-newline count matching Task 1's finding — shown here as one LF, the verified-passing form):
```c
        /* Preset sizes with a single iteration are digest-validated against
         * DaCapo. Emit exactly the bytes that reproduce the reference digest
         * (verified in Phase 1 Task 1) and nothing else. */
        bool digest_mode = (size != NULL) && (iterations == 1);
        if (digest_mode) {
            printf("\nDecoded %d files out of %d successfully (%d%%)\n",
                   decoded, total, total > 0 ? decoded * 100 / total : 0);
        } else if (total > 1) {
            printf("\nDecoded %d files out of %d successfully (%d%%)\n",
                   decoded, total, total > 0 ? decoded * 100 / total : 0);
        }
```
(If Task 1 found the digest needs two trailing LFs, the `digest_mode` branch's format string gets `...\n\n`; the non-digest branch keeps `...\n`.)

- [ ] **Step 4: Re-run the regression test and the digest check**

Run:
```bash
bash c-zxing/test_summary_bytes.sh
bash c-zxing/tools/verify_digest.sh -s small 2>&1 | tail -3
```
Expected: test PASS; small digest still MATCHES `04f4a7b47096581eb50cee952eef21eacf609a22`.

- [ ] **Step 5: Commit**

```bash
git add c-zxing/zxing.c c-zxing/test_summary_bytes.sh
git commit -m "feat(zxing): explicit digest-mode summary emission for preset sizes"
```

---

### Task 3: Audit and silence all stderr writes (stderr digest must be empty)

Gate requires `-s small` and `-s default` to produce empty stderr (digest `da39a3ee5e6b4b0d3255bfef95601890afd80709`). stb_image and any debug prints must not leak to stderr.

**Files:**
- Inspect: all of `c-zxing/*.c`
- Modify: any file with a stray `fprintf(stderr, ...)` on the decode path

- [ ] **Step 1: Enumerate every stderr write**

Run:
```bash
cd benchmarks/c-zxing
grep -rn "fprintf(stderr\|perror\|fputs.*stderr\|fwrite.*stderr" *.c
```
Expected: a list. Usage/error-exit messages (in `print_usage`, unknown-size, fopen failures) are fine — they only fire on misuse, not on a valid `-s small|default` run. Flag any that can fire during normal decoding (e.g. image-load warnings, decoder debug prints).

- [ ] **Step 2: Confirm stderr is empty on a real run (the actual test)**

Run:
```bash
./zxing -s small  2>/tmp/zx_small.err  >/dev/null
./zxing -s default 2>/tmp/zx_def.err   >/dev/null
wc -c /tmp/zx_small.err /tmp/zx_def.err
```
Expected: both `0`. If non-zero, Step 1's grep identifies the culprit; route it to a debug logfile guarded by an env var (e.g. `getenv("ZXING_DEBUG")`) or delete it.

- [ ] **Step 3: Apply fixes for any decode-path stderr writes found**

For each offending site, wrap or remove. Example pattern for a debug print:
```c
/* was: fprintf(stderr, "warn: ...\n"); */
if (getenv("ZXING_DEBUG")) fprintf(stderr, "warn: ...\n");
```

- [ ] **Step 4: Re-verify empty stderr**

Run:
```bash
./zxing -s small 2>/tmp/zx_small.err >/dev/null; wc -c /tmp/zx_small.err
./zxing -s default 2>/tmp/zx_def.err >/dev/null; wc -c /tmp/zx_def.err
```
Expected: both `0`.

- [ ] **Step 5: Commit (only if changes were needed)**

```bash
git add -A c-zxing/
git commit -m "fix(zxing): keep stderr empty on preset runs (gate: empty stderr digest)"
```

---

### Task 4: Verify file-traversal order matches Java's sorted walk

C uses `qsort(strcmp)` over recursively collected absolute paths (`zxing.c:222-225`). Java uses `Files.walk().sorted()` (UTF-8 lexicographic on relative paths). For ASCII filenames these agree; verify empirically against the oracle's path order.

**Files:**
- Inspect: `c-zxing/zxing.c:30-32` (`cmp_str`), `:222-225`
- Reference: `c-zxing/golden/default-oracle.tsv` (Java's emission order)

- [ ] **Step 1: Compare C's path order to the oracle's path order**

Run:
```bash
cd benchmarks/c-zxing
./zxing -s default --emit-oracle-tsv /tmp/c_def.tsv >/dev/null
# Unique image paths in C order vs oracle order (oracle may have multi-rows/path):
tail -n +2 /tmp/c_def.tsv            | cut -f1 | awk '!seen[$0]++' > /tmp/c_order.txt
tail -n +2 golden/default-oracle.tsv | cut -f1 | awk '!seen[$0]++' > /tmp/j_order.txt
diff /tmp/c_order.txt /tmp/j_order.txt && echo "ORDER MATCHES"
```
Expected: `ORDER MATCHES`. The validate tool diffs *per path* not by position, so order does not affect Gate B — but a divergence here would mean C and Java disagree on *which files are images* (e.g. `.gif` handling). Investigate any diff as a set-membership problem, not just ordering.

- [ ] **Step 2: If the path SETS differ, diagnose image-extension / gif handling**

Run (only if Step 1 showed missing/extra paths):
```bash
comm -23 /tmp/j_order.txt /tmp/c_order.txt  # in Java, not C  (C failed to enumerate)
comm -13 /tmp/j_order.txt /tmp/c_order.txt  # in C, not Java  (C over-enumerated)
```
A `.gif` that Java's `ImageIO` reads but stb_image rejects (or vice versa) shows here. Record findings; fixing image enumeration is in scope for this task only if the *set* differs. (Decode correctness on those files is Phase 6.)

- [ ] **Step 3: Commit any enumeration fix**

```bash
git add c-zxing/zxing.c
git commit -m "fix(zxing): align image enumeration with Java oracle file set"
```
(Skip if Step 1 already matched.)

---

### Task 5: Re-establish the baseline and confirm no regression

- [ ] **Step 1: Run the full fidelity harness and record numbers**

Run:
```bash
cd benchmarks/c-zxing
make test-fidelity 2>&1 | tee /tmp/zx_phase1_fidelity.txt
```
Expected: small per-image mismatches == 1 (the known multi-barcode case), default per-image mismatches ≤ 634 (the frozen baseline; Phase 1 changes no decoder so it should be exactly 634 unless Task 4 fixed enumeration). Small digest PASS. Default digest still FAIL — expected.

- [ ] **Step 2: Assert the non-regression invariant**

Confirm default mismatches did not *increase* vs the baseline 634. If Task 4 changed the image set, the number may move; record the new baseline in `golden/baseline-report-phase0.md` with justification.

- [ ] **Step 3: Commit the Phase 1 exit record**

```bash
git add c-zxing/golden/baseline-report-phase0.md
git commit -m "docs(zxing): Phase 1 exit — stderr empty, summary bytes locked, order verified"
```

---

## Phase 1 Exit Criteria

- `-s small` stdout reproduces digest `04f4a7b47096581eb50cee952eef21eacf609a22`; stdout bytes identical across 3 runs.
- `-s small` and `-s default` stderr are empty (0 bytes).
- C's enumerated image set equals Java's oracle path set.
- Default per-image mismatches not worse than the recorded baseline.
- Default digest still FAILS (expected — closes after Phases 2–6).
