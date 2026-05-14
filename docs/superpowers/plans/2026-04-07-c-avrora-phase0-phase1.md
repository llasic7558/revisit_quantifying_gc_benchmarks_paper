# c-avrora Phase 0 + Phase 1 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Land Phase 0 (Java avrora reference + golden harness) and Phase 1 (ELF loader + AVR ISA decoder + interpreter core + single-mote driver) of the c-avrora port. At the end of this plan, `./avrora --trace=10000 <CntToRfm.elf>` matches Java avrora's instruction trace byte-for-byte for the first 10,000 instructions, and goldens for all three validation tiers (trace / events / digest) are committed for small and default presets.

**Architecture:** New `benchmarks/c-avrora/` directory patterned on `c-fop/` and `c-pmd/`. Phase 0 stands up `tools/gen_goldens.sh` that invokes `avrora.Main` directly from the DaCapo-bundled `avrora-cvs-20131011.jar`, running `TraceMonitor` and other monitors to produce goldens under `golden/`. Phase 1 writes a C11 single-mote driver with a hand-rolled ELF32 AVR parser, a pure-decode `avr_isa.c` + switch-dispatch `avr_interp.c` interpreter, a stub ATmega128 CPU with logging I/O registers, and a `tracer.c` that emits the same canonical trace format as the Phase 0 normalizer. Byte-exact golden comparison via `make test-trace`.

**Tech Stack:** C11, GNU Make, pthreads (unused in Phase 1 but linked), Python 3 for normalizers, Java (any JDK) for running the reference avrora. No new external dependencies.

**Reference spec:** `docs/superpowers/specs/2026-04-07-c-avrora-design.md` (canonical; commit `f7f2017` on `master`)

**Key facts baked into this plan (verified during planning):**

- Real avrora jar: `dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar`. Contains `avrora.Main`, `avrora.monitors.TraceMonitor`, `avrora.sim.mcu.ATMega128`, `avrora.sim.radio.CC1000Radio`, `avrora.arch.avr.AVRInterpreter`. This jar — not the top-level `dacapo-23.11-MR2-chopin.jar` — is what we invoke for golden generation.
- TinyOS ELFs live at `dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf` (17,845 bytes) and `RfmToLeds.elf` (17,290 bytes).
- DaCapo `small` args: `-seconds=30 -platform=mica2 -simulation=sensor-network -nodecount=2,1 -stagger-start=1000000 CntToRfm.elf RfmToLeds.elf` (from `META-INF/cnf/avrora.cnf`). Total motes in `small` = 3 (2 + 1), in `default` = 9 (6 + 3).
- DaCapo's stderr digest is the SHA-1 of the empty string — zero correctness signal, which is why we invent our own goldens.

---

## Amendment (2026-04-07, during execution)

Task P0-04 discovered that the real avrora trace monitor output format
differs from what this plan originally assumed, and that avrora's
disassembler uses a non-standard AVR mnemonic convention. Rather than
rewriting every task in place, this amendment documents the corrections
applied during execution. **Tasks P0-05 through P1-11 follow this
amendment, not the original body text.**

### A1. Canonical Tier-A trace format

**Original assumed format (do NOT use):**
```
<cycle> <pc> <mnemonic> <operands> <sreg> <regfile_fnv1a>
```

**Actual avrora format (4 fields, no SREG/regfile):**
```
<cycles> 0x<pc-4hex> <mnemonic> <operands>
```

Canonical Tier-A header becomes:
```
# c-avrora tier-A trace v1
# fields: cycles pc mnemonic operands
```

SREG and regfile correctness is deferred to Phase 3's Tier-C end-state
digest. Adding per-instruction SREG/regfile would require writing a
custom avrora Monitor plug-in; the cost/benefit doesn't justify it in
Phase 1.

### A2. Raw avrora trace line layout

Each raw trace line emitted by `avrora.Main -monitors=trace` looks like:
```
   <node>     <time>  0x<pc>: <mnemonic> <operands>
```

- Leading whitespace + 3-char node id, column-aligned.
- Time in decimal cycles.
- Bracketed between "Simulation events" and "Trace results" horizontal
  rules. The normalizer must extract only the lines between these
  markers.

### A3. Avrora mnemonic naming convention (non-standard)

Avrora's disassembler encodes AVR addressing modes into the mnemonic
name rather than the operand text. The c-avrora `avr_isa_mnemonic()`
and `avr_isa_format_operands()` functions MUST match this convention
so the C tracer output is byte-identical to Java avrora.

| AVR ISA (Atmel) | Avrora mnemonic | Operand form |
|---|---|---|
| `LD Rd, X`    | `ld`    | `r<d>, X`  |
| `LD Rd, X+`   | `ldpi`  | `r<d>, X`  |
| `LD Rd, -X`   | `ldpd`  | `r<d>, X`  |
| `LD Rd, Y` / `Y+q` | `ld` / `ldd` | `r<d>, Y` / `r<d>, Y+<q>` |
| `LD Rd, Y+`   | `ldpi`  | `r<d>, Y`  |
| `LD Rd, -Y`   | `ldpd`  | `r<d>, Y`  |
| `LD Rd, Z` / `Z+q` | `ld` / `ldd` | `r<d>, Z` / `r<d>, Z+<q>` |
| `LD Rd, Z+`   | `ldpi`  | `r<d>, Z`  |
| `LD Rd, -Z`   | `ldpd`  | `r<d>, Z`  |
| `ST X, Rr`    | `st`    | `X, r<r>`  |
| `ST X+, Rr`   | `stpi`  | `X, r<r>`  |
| `ST -X, Rr`   | `stpd`  | `X, r<r>`  |
| `ST Y/Y+/-Y/Y+q`, `ST Z/...` | same pattern: `st`/`stpi`/`stpd`/`std` | |
| `LPM` (implicit R0, Z) | `lpm` | (no operands) |
| `LPM Rd, Z`   | `lpmd`  | `r<d>, Z`  |
| `LPM Rd, Z+`  | `lpmpi` | `r<d>, Z`  |
| `ELPM Rd, Z`  | `elpmd` | `r<d>, Z`  |
| `ELPM Rd, Z+` | `elpmpi`| `r<d>, Z`  |

The ISA decoder opcode enum stays named by Atmel convention
(`AVR_OP_LD_XP` for post-increment etc.); only the mnemonic and operand
formatting functions follow avrora's naming.

### A4. Operand canonical form (all numerics in decimal)

Avrora prints numeric operands in **decimal**, not hex:

- `ldi r28, 255` (not `0xFF`)
- `out 63, r1` (I/O address 0x3F → 63)
- `brne -5` (signed decimal displacement)
- `rjmp 2` (word-level displacement)
- `jmp 444` (2-word instruction target, word address in decimal)
- `cpi r26, 4`, `sbci r27, 0`

Spaces: exactly one space after each comma (`, `), no spaces inside
register names or before commas.

PC values are the **only** hex fields, lowercase `0x` prefix,
4 hex digits (`0x0378`).

### A5. Decoder/interpreter opcodes to add

The original plan task P1-05's decoder switch did not cover:

- **ELPM** (extended LPM) — opcodes `0x95D8` (ELPM, implicit R0/Z),
  `0x9006`/mask `0xFE0F` (ELPM Rd, Z — not standard but avrora may
  decode this), `0x9007`/mask `0xFE0F` (ELPM Rd, Z+). ELPM uses
  RAMPZ:Z for a 24-bit flash address.
- **LPM Rd, Z** / `LPM Rd, Z+` at `0x9004`/`0x9005` are already in the
  plan, but mnemonic must return `lpmd`/`lpmpi`, not both `lpm`.

These are additive to the plan — the existing cases are kept, new ELPM
cases are added alongside, the mnemonic table is edited.

### A6. Normalizer simplifications

The normalizer becomes **much simpler** than originally planned:

1. Read lines between "Simulation events" and "Trace results" rules.
2. For each line matching `^\s*<node>\s+<time>\s+0x<pc>:\s+<rest>$`:
   emit `<time> 0x<pc> <rest>` (stripped of leading whitespace).
3. Truncate to `--max-instructions`.

No operand reformatting is required on the Java side because we're
trusting avrora's own disassembler as canonical. The **C tracer** must
exactly match avrora's operand formatting — that's where the discipline
lives.

### A7. Per-node trace filtering

The trace monitor outputs all nodes' instructions into a single
interleaved stream. For the Tier-A per-mote goldens, the normalizer
filters by node id (the `<node>` column). `gen_goldens.sh` passes
`--node <id>` to the normalizer.

### A8. Per-monitor capability discovery results

Task P0-04 enumerated the available monitors in the bundled jar:

**Available:** `trace`, `interrupts`, `ioregs`, `leds`, `memory`,
`packet`, `profile`, `sleep`, `stack`, `calls`, `break`, `calltree`,
`retaddr`, `simperf`, `sniffer`, `trip-time`.

**NOT available** (the plan's original Tier-B monitor names were
aspirational): `timer`, `gpio`, `radio`, `adc`.

Substitutions for Tier-B `gen_goldens.sh` event-stream generation:

- `timer` → use `ioregs` (timer I/O registers show timer state changes)
- `gpio` → use `ioregs` AND `leds` (Mica2 LEDs are GPIOs)
- `radio` → use `packet` (CC1000 packet-level events)
- `adc` → use `ioregs` (ADC I/O registers)

Tier-B normalization becomes more complex because `ioregs` output
format differs per register. Since Tier-B is only for events committed
to golden/ (Phase 2+3 consume them), Tier-B correctness can be deferred
and the normalizer can be best-effort in this plan: a pass-through
that strips noise (timestamps, banners) and leaves the rest. The
canonical comparison happens in Phase 2 when the C peripherals exist.

### A9. Tier-C end-state digest

Avrora's `profile` and `stack` monitors emit summary reports at sim
end, but they do not include `final_pc`, `sreg`, `regfile_fnv1a`,
`sram_fnv1a`, or `flash_fnv1a`. Building a `DigestMonitor.java`
plug-in against avrora's `MonitorFactory` API is still the right
approach, but **Task P0-07's DigestMonitor.java source will need the
class signatures adjusted** to match what's actually in
`avrora-cvs-20131011.jar`. Compile errors are expected on the first
try; the plan already flags this risk.

Ahead of Phase 3 (which is when Tier-C goldens will actually be
consumed), an acceptable Phase-1 fallback is to commit a
**placeholder** Tier-C digest file with a single `# placeholder`
comment line — Phase 3 regenerates the real goldens once the custom
monitor compiles.

---

## File Structure

### Phase 0 (golden harness — no C code)

Created:
- `benchmarks/c-avrora/` — new directory
- `benchmarks/c-avrora/README.md` — brief orientation note (pointer to spec, how to regenerate goldens)
- `benchmarks/c-avrora/reference-java/AVRORA_JAR.md` — documents which jar is the ground truth
- `benchmarks/c-avrora/tools/gen_goldens.sh` — bash driver
- `benchmarks/c-avrora/tools/run_java_avrora.sh` — thin wrapper that invokes `avrora.Main` via `java -cp`
- `benchmarks/c-avrora/tools/normalize_trace.py` — canonicalize tier-A output (both Java and C)
- `benchmarks/c-avrora/tools/normalize_events.py` — canonicalize tier-B output
- `benchmarks/c-avrora/tools/normalize_digest.py` — canonicalize tier-C output
- `benchmarks/c-avrora/tools/DigestMonitor.java` — small custom Java monitor emitting the Tier-C fields at sim end (see Task P0-07 for full source)
- `benchmarks/c-avrora/symbols/gen_symbols.sh` — produce `.sym` sidecar via `avr-objdump`
- `benchmarks/c-avrora/symbols/CntToRfm.sym` (committed output of gen_symbols.sh)
- `benchmarks/c-avrora/symbols/RfmToLeds.sym` (committed output of gen_symbols.sh)
- `benchmarks/c-avrora/golden/trace_CntToRfm_mote0.txt`
- `benchmarks/c-avrora/golden/trace_CntToRfm_mote1.txt`
- `benchmarks/c-avrora/golden/trace_RfmToLeds_mote2.txt`
- `benchmarks/c-avrora/golden/events_small.txt`
- `benchmarks/c-avrora/golden/events_default.txt`
- `benchmarks/c-avrora/golden/digest_small.txt`
- `benchmarks/c-avrora/golden/digest_default.txt`
- `benchmarks/c-avrora/.gitignore` — ignores `scratch/`, `*.o`, the `avrora` binary, test binaries

### Phase 1 (C skeleton + ELF loader + ISA decoder + interpreter)

Created:
- `benchmarks/c-avrora/Makefile`
- `benchmarks/c-avrora/avrora.h` — shared header (forward declarations, `TRACKED_*` macros, `mote_state_t` struct)
- `benchmarks/c-avrora/avrora.c` — CLI driver, single-mote `--trace=N <elf>` entry
- `benchmarks/c-avrora/alloc_track.c` — global allocation counters, copied convention from c-pmd
- `benchmarks/c-avrora/elf_loader.h` / `.c` — ELF32 AVR parser
- `benchmarks/c-avrora/avr_isa.h` / `.c` — pure decoder: 16-bit word → `avr_insn_t`
- `benchmarks/c-avrora/avr_interp.h` / `.c` — executor: one static function per opcode family, dispatch switch
- `benchmarks/c-avrora/atmega128.h` / `.c` — CPU state struct (PC, regfile, SRAM, SREG, SP) + logging I/O register dispatch
- `benchmarks/c-avrora/tracer.h` / `.c` — emit canonical tier-A trace lines
- `benchmarks/c-avrora/test_elf_loader_main.c`
- `benchmarks/c-avrora/test_avr_isa_main.c`
- `benchmarks/c-avrora/test_avr_interp_main.c`
- `benchmarks/c-avrora/test_tracer_main.c`

Modified:
- `benchmarks/C_BENCHMARKS.md` — add row for c-avrora *(Phase 1)*

---

## Phase 0: Reference Java + Golden Harness

### Task P0-01: Create c-avrora directory skeleton

**Files:**
- Create: `benchmarks/c-avrora/.gitignore`
- Create: `benchmarks/c-avrora/README.md`
- Create: `benchmarks/c-avrora/scratch/.gitkeep`
- Create: `benchmarks/c-avrora/golden/.gitkeep`
- Create: `benchmarks/c-avrora/symbols/.gitkeep`
- Create: `benchmarks/c-avrora/tools/.gitkeep`
- Create: `benchmarks/c-avrora/reference-java/.gitkeep`

- [ ] **Step 1: Create the directory and subdirectories**

Run from `benchmarks/`:
```bash
mkdir -p c-avrora/scratch c-avrora/golden c-avrora/symbols c-avrora/tools c-avrora/reference-java
touch c-avrora/scratch/.gitkeep c-avrora/golden/.gitkeep c-avrora/symbols/.gitkeep c-avrora/tools/.gitkeep c-avrora/reference-java/.gitkeep
```

- [ ] **Step 2: Write `c-avrora/.gitignore`**

```
# Build artifacts
*.o
*.dSYM/
avrora
avrora_mimalloc
avrora_jemalloc
avrora_tcmalloc
test_*_main

# Run outputs
scratch/*
!scratch/.gitkeep

# Reference Java working tree (see reference-java/AVRORA_JAR.md)
reference-java/extracted/
```

- [ ] **Step 3: Write `c-avrora/README.md`**

```markdown
# c-avrora

C port of the DaCapo avrora benchmark (AVR sensor-network simulator).

**Spec:** `../docs/superpowers/specs/2026-04-07-c-avrora-design.md`

**Current phase:** Phase 1 — ELF loader + AVR ISA decoder + single-mote interpreter.
Tier-A instruction-trace validation passes for `CntToRfm.elf` first 10K instructions.

**Regenerating goldens:**

```
./tools/gen_goldens.sh   # produces golden/ from avrora-cvs-20131011.jar
```

**Running:**

```
make                     # build ./avrora
./avrora --trace=10000 ../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf > scratch/trace.txt
make test-trace          # byte-compare scratch/trace_* against golden/trace_*
```

See the design spec for architecture and porting policy.
```

- [ ] **Step 4: Commit**

```bash
cd benchmarks
git add c-avrora/.gitignore c-avrora/README.md c-avrora/scratch/.gitkeep c-avrora/golden/.gitkeep c-avrora/symbols/.gitkeep c-avrora/tools/.gitkeep c-avrora/reference-java/.gitkeep
git commit -m "feat(c-avrora): Phase 0 — directory skeleton"
```

---

### Task P0-02: Verify DaCapo-bundled avrora jar is usable

**Files:**
- Create: `benchmarks/c-avrora/reference-java/AVRORA_JAR.md`

- [ ] **Step 1: Confirm the jar exists and lists its core classes**

Run from `benchmarks/`:
```bash
test -f dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar && echo OK
unzip -l dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar | grep -cE 'avrora/(Main|sim/mcu/ATMega128|sim/radio/CC1000Radio|arch/avr/AVRInterpreter|monitors/TraceMonitor)\.class'
```
Expected: `OK` and a count ≥ 5.

- [ ] **Step 2: Confirm `avrora.Main -help` runs and lists actions**

Run:
```bash
java -cp dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar avrora.Main -help 2>&1 | head -40
```
Expected: a usage banner mentioning actions like `simulate`, `analyze-stack`, `disassemble`. If `java` is missing, install any JDK 11+ first.

- [ ] **Step 3: Confirm the TinyOS ELFs are accessible**

Run:
```bash
ls -la dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf dacapo-23.11-MR2-chopin/dat/avrora/tinyos/RfmToLeds.elf
```
Expected: both files exist, each 17–18 KB.

- [ ] **Step 4: Run a trivial `simulate` to confirm the sim path is wired**

Run:
```bash
cd benchmarks
java -cp dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar avrora.Main \
    -action=simulate \
    -platform=mica2 \
    -seconds=0.01 \
    -input=auto \
    dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf 2>&1 | tail -20
```
Expected: successful simulation output ending with stats. If it errors out, stop and diagnose before continuing — the rest of Phase 0 depends on this invocation working.

- [ ] **Step 5: Write `c-avrora/reference-java/AVRORA_JAR.md`**

```markdown
# Reference avrora jar

**Path:** `../../dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar`
**Source:** UCLA avrora, CVS tag `20131011` (matches `META-INF/cnf/avrora.cnf`).
**Entry class:** `avrora.Main`

This jar is the **authoritative reference** for all c-avrora goldens. The jar
ships with the DaCapo 23.11 chopin release under `dacapo-23.11-MR2-chopin/jar/avrora/`
and contains `avrora.Main`, `avrora.monitors.*`, `avrora.sim.mcu.ATMega128`,
`avrora.sim.radio.CC1000Radio`, and the full AVR interpreter.

`tools/gen_goldens.sh` invokes `avrora.Main` directly from this jar (not via
the DaCapo Harness) so we can pass `-monitors=trace,...` and other CLI flags
that Harness does not expose.

**Do not re-extract from a public mirror.** The CVS-20131011 tag on SourceForge
may differ from what DaCapo bundled. Always use this jar as ground truth.

For side-by-side C-vs-Java reading during opcode porting, decompile the
relevant classes on demand with `cfr` or `javap -c` — the decompiled output
goes under `reference-java/extracted/` (git-ignored) so it can be regenerated.
```

- [ ] **Step 6: Commit**

```bash
cd benchmarks
git add c-avrora/reference-java/AVRORA_JAR.md
git commit -m "docs(c-avrora): document avrora jar as golden source of truth"
```

---

### Task P0-03: `run_java_avrora.sh` wrapper

**Files:**
- Create: `benchmarks/c-avrora/tools/run_java_avrora.sh`

- [ ] **Step 1: Write the wrapper**

`benchmarks/c-avrora/tools/run_java_avrora.sh`:
```bash
#!/usr/bin/env bash
# run_java_avrora.sh — invoke bundled avrora.Main with consistent classpath.
#
# Usage:
#   run_java_avrora.sh <action-args...>
#
# The script resolves the avrora jar and data dir relative to the benchmarks
# root so callers can be run from any CWD. All args are passed through verbatim
# to avrora.Main.

set -euo pipefail

# Resolve benchmarks root (the directory containing this file's grand-grandparent).
SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
BENCH_ROOT="$( cd "$SCRIPT_DIR/../.." && pwd )"

JAR="$BENCH_ROOT/dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar"
if [[ ! -f "$JAR" ]]; then
    echo "ERROR: avrora jar not found at $JAR" >&2
    exit 1
fi

exec java -cp "$JAR" avrora.Main "$@"
```

- [ ] **Step 2: Make it executable and sanity-check**

```bash
cd benchmarks
chmod +x c-avrora/tools/run_java_avrora.sh
c-avrora/tools/run_java_avrora.sh -help 2>&1 | head -5
```
Expected: usage banner with no shell errors.

- [ ] **Step 3: Commit**

```bash
cd benchmarks
git add c-avrora/tools/run_java_avrora.sh
git commit -m "feat(c-avrora): add run_java_avrora.sh wrapper for reference jar"
```

---

### Task P0-04: Discover avrora's trace monitor CLI

**Files:** none (investigation task; captures findings into `gen_goldens.sh` next)

- [ ] **Step 1: List available monitors**

```bash
cd benchmarks
c-avrora/tools/run_java_avrora.sh -help -monitors 2>&1 | tail -80
```
Expected: a list of monitors including `trace`, `calls`, `interrupts`, possibly `gpio`, `radio`, etc. **Record the exact monitor names** for later tasks. If `trace` is not listed here, fall back to exploring `-monitors=?`.

- [ ] **Step 2: Smoke-test the trace monitor**

```bash
cd benchmarks
c-avrora/tools/run_java_avrora.sh \
    -action=simulate \
    -platform=mica2 \
    -monitors=trace \
    -seconds=0.00001 \
    dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf 2>&1 | head -30
```
Expected: output showing per-instruction entries (PC, opcode, possibly register file). Exact format varies; you will normalize it in the next task. If the output is empty or the monitor errors, consult `-help -monitors=trace` for the correct monitor-scoped flags (e.g. `-trace-start`, `-trace-nodes=<id>`).

- [ ] **Step 3: Record findings in a short comment inside `gen_goldens.sh` (done in Task P0-05). No commit here.**

---

### Task P0-05: `gen_goldens.sh` — invoke avrora for all three tiers

**Files:**
- Create: `benchmarks/c-avrora/tools/gen_goldens.sh`

- [ ] **Step 1: Write the driver**

`benchmarks/c-avrora/tools/gen_goldens.sh`:
```bash
#!/usr/bin/env bash
# gen_goldens.sh — produce golden/ files for c-avrora from the reference
# avrora jar (dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar).
#
# Produces three tiers:
#   Tier A: per-mote instruction trace, first 10000 instructions
#   Tier B: per-preset event stream, first 100 ms of simulated time
#   Tier C: per-preset end-state digest after full 30 simulated seconds
#
# All outputs pass through tools/normalize_*.py before being committed.

set -euo pipefail

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
C_AVRORA="$( cd "$SCRIPT_DIR/.." && pwd )"
BENCH_ROOT="$( cd "$C_AVRORA/.." && pwd )"

GOLDEN="$C_AVRORA/golden"
SCRATCH="$C_AVRORA/scratch"
RUNJ="$SCRIPT_DIR/run_java_avrora.sh"

TINYOS="$BENCH_ROOT/dacapo-23.11-MR2-chopin/dat/avrora/tinyos"
CNT="$TINYOS/CntToRfm.elf"
RFM="$TINYOS/RfmToLeds.elf"

mkdir -p "$GOLDEN" "$SCRATCH"

# ----- Preset definitions (from META-INF/cnf/avrora.cnf) -----
SMALL_ARGS=(
    -action=simulate
    -platform=mica2
    -simulation=sensor-network
    -seconds=30
    -nodecount=2,1
    -stagger-start=1000000
    "$CNT" "$RFM"
)
DEFAULT_ARGS=(
    -action=simulate
    -platform=mica2
    -simulation=sensor-network
    -seconds=30
    -nodecount=6,3
    -stagger-start=1000000
    "$CNT" "$RFM"
)

# ----- Tier A: per-mote instruction trace -----
# Separate invocation per mote, since avrora's trace monitor is per-node.
echo "==> Tier A: instruction trace (first 10,000 instructions per mote)"
for target in \
    "0:CntToRfm:$CNT" \
    "1:CntToRfm:$CNT" \
    "2:RfmToLeds:$RFM" ; do
    id="${target%%:*}"
    rest="${target#*:}"
    name="${rest%%:*}"
    elf="${rest#*:}"
    raw="$SCRATCH/trace_${name}_mote${id}.raw"
    out="$GOLDEN/trace_${name}_mote${id}.txt"
    "$RUNJ" \
        "${SMALL_ARGS[@]/-seconds=30/-seconds=2}" \
        -monitors=trace \
        -trace-nodes="$id" \
        > "$raw" 2>&1 || true
    python3 "$SCRIPT_DIR/normalize_trace.py" \
        --max-instructions 10000 \
        --mote "$id" \
        < "$raw" > "$out"
done

# ----- Tier B: event stream -----
echo "==> Tier B: event stream (first 100 ms of simulated time)"
for preset in small default; do
    if [[ "$preset" == "small" ]]; then
        args=("${SMALL_ARGS[@]}")
    else
        args=("${DEFAULT_ARGS[@]}")
    fi
    raw="$SCRATCH/events_${preset}.raw"
    out="$GOLDEN/events_${preset}.txt"
    "$RUNJ" \
        "${args[@]/-seconds=30/-seconds=0.1}" \
        -monitors=interrupts,gpio,timers,radio \
        > "$raw" 2>&1 || true
    python3 "$SCRIPT_DIR/normalize_events.py" \
        < "$raw" > "$out"
done

# ----- Tier C: end-state digest -----
echo "==> Tier C: end-state digest (full 30 simulated seconds)"
for preset in small default; do
    if [[ "$preset" == "small" ]]; then
        args=("${SMALL_ARGS[@]}")
    else
        args=("${DEFAULT_ARGS[@]}")
    fi
    raw="$SCRATCH/digest_${preset}.raw"
    out="$GOLDEN/digest_${preset}.txt"
    # DigestMonitor.java is a small custom monitor compiled into
    # scratch/classes/ by tools/compile_digest_monitor.sh (Task P0-07).
    # Until that exists, we fall back to the built-in profile+stack monitors
    # and extract the fields we need.
    "$RUNJ" \
        "${args[@]}" \
        -monitors=profile,stack \
        > "$raw" 2>&1 || true
    python3 "$SCRIPT_DIR/normalize_digest.py" \
        < "$raw" > "$out"
done

echo "==> Done. Goldens in $GOLDEN"
ls -la "$GOLDEN"
```

- [ ] **Step 2: Make it executable**

```bash
cd benchmarks
chmod +x c-avrora/tools/gen_goldens.sh
```

- [ ] **Step 3: Commit (script only — goldens committed after normalizers exist)**

```bash
cd benchmarks
git add c-avrora/tools/gen_goldens.sh
git commit -m "feat(c-avrora): add gen_goldens.sh driver for all three tiers"
```

---

### Task P0-06: Trace normalizer

**Files:**
- Create: `benchmarks/c-avrora/tools/normalize_trace.py`
- Create: `benchmarks/c-avrora/tools/test_normalize_trace.py`

- [ ] **Step 1: Write a failing pytest for the normalizer**

`benchmarks/c-avrora/tools/test_normalize_trace.py`:
```python
"""Unit tests for normalize_trace.py."""
import io
import subprocess
import sys
from pathlib import Path

SCRIPT = Path(__file__).parent / "normalize_trace.py"


def run(stdin: str, args: list[str]) -> str:
    result = subprocess.run(
        [sys.executable, str(SCRIPT), *args],
        input=stdin,
        capture_output=True,
        text=True,
        check=True,
    )
    return result.stdout


def test_empty_input_produces_header_only():
    out = run("", ["--mote", "0", "--max-instructions", "100"])
    lines = out.strip().splitlines()
    assert lines[0] == "# c-avrora tier-A trace v1"
    assert lines[1] == "# fields: cycle pc mnemonic operands sreg regfile_fnv1a"
    assert len(lines) == 2


def test_truncates_to_max_instructions():
    raw = "\n".join(
        f"{i} 0x{i:04x} nop  0x00 0x00000000" for i in range(500)
    )
    out = run(raw, ["--mote", "0", "--max-instructions", "10"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert len(body) == 10


def test_strips_jvm_timestamps_and_thread_ids():
    raw = (
        "[2026-04-07T12:34:56.789Z][avrora-worker-3] 0 0x0000 jmp 0x0056 0x00 0xdeadbeef\n"
        "[2026-04-07T12:34:56.790Z][avrora-worker-3] 4 0x0056 eor r1, r1 0x02 0xdeadbeef\n"
    )
    out = run(raw, ["--mote", "0", "--max-instructions", "100"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == [
        "0 0x0000 jmp 0x0056 0x00 0xdeadbeef",
        "4 0x0056 eor r1,r1 0x02 0xdeadbeef",
    ]


def test_canonicalizes_operand_whitespace():
    raw = "0 0x0000 ldi   r16 ,  0xff 0x00 0x00000000\n"
    out = run(raw, ["--mote", "0", "--max-instructions", "100"])
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == ["0 0x0000 ldi r16,0xff 0x00 0x00000000"]
```

- [ ] **Step 2: Run the test to verify it fails**

```bash
cd benchmarks/c-avrora/tools
python3 -m pytest test_normalize_trace.py -v
```
Expected: FAIL — `normalize_trace.py` does not exist yet.

- [ ] **Step 3: Implement `normalize_trace.py`**

`benchmarks/c-avrora/tools/normalize_trace.py`:
```python
#!/usr/bin/env python3
"""normalize_trace.py — canonicalize tier-A instruction traces.

Reads raw tier-A trace output on stdin, writes the canonical form on stdout.
The canonical form is:

    # c-avrora tier-A trace v1
    # fields: cycle pc mnemonic operands sreg regfile_fnv1a
    <cycle> <pc-hex> <mnemonic> <operands-no-spaces> <sreg-hex> <regfile-fnv1a-hex>

Both Java avrora and the C interpreter output are run through this filter
before being committed / compared.

Preprocessing:
  - Strip `[timestamp][thread]` prefixes from Java logging.
  - Strip blank lines and comment lines.
  - Canonicalize operand lists: collapse whitespace around commas, drop
    trailing whitespace.
  - Truncate to `--max-instructions` body lines.
"""

from __future__ import annotations

import argparse
import re
import sys

HEADER = [
    "# c-avrora tier-A trace v1",
    "# fields: cycle pc mnemonic operands sreg regfile_fnv1a",
]

# Matches a leading Java logging prefix like [2026-...][avrora-worker-3]
JVM_PREFIX = re.compile(r"^(?:\[[^\]]*\]\s*)+")

# Matches the six fields: cycle pc mnemonic operands sreg regfile_fnv1a.
# "operands" may contain commas and spaces; we consume everything between
# the mnemonic and the last two hex tokens.
LINE = re.compile(
    r"^\s*(\d+)\s+(0x[0-9a-fA-F]+)\s+([a-zA-Z][a-zA-Z0-9_]*)\s+(.*?)\s+"
    r"(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)\s*$"
)


def canonicalize_operands(ops: str) -> str:
    # Collapse all whitespace, then ensure commas are tight (no spaces around).
    squeezed = re.sub(r"\s+", "", ops)
    return squeezed


def normalize_line(raw: str) -> str | None:
    stripped = JVM_PREFIX.sub("", raw).strip()
    if not stripped or stripped.startswith("#"):
        return None
    m = LINE.match(stripped)
    if not m:
        return None
    cycle, pc, mnem, ops, sreg, regfile = m.groups()
    return f"{cycle} {pc} {mnem} {canonicalize_operands(ops)} {sreg} {regfile}"


def main() -> int:
    p = argparse.ArgumentParser(description="Canonicalize tier-A trace output")
    p.add_argument("--mote", required=True, help="Mote ID (informational)")
    p.add_argument(
        "--max-instructions",
        type=int,
        required=True,
        help="Truncate to this many body lines",
    )
    args = p.parse_args()

    out_lines = list(HEADER)
    body_count = 0
    for raw in sys.stdin:
        line = normalize_line(raw)
        if line is None:
            continue
        out_lines.append(line)
        body_count += 1
        if body_count >= args.max_instructions:
            break

    sys.stdout.write("\n".join(out_lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 4: Make it executable and rerun the test**

```bash
cd benchmarks/c-avrora/tools
chmod +x normalize_trace.py
python3 -m pytest test_normalize_trace.py -v
```
Expected: all 4 tests PASS.

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add c-avrora/tools/normalize_trace.py c-avrora/tools/test_normalize_trace.py
git commit -m "feat(c-avrora): add tier-A trace normalizer with unit tests"
```

---

### Task P0-07: Event and digest normalizers + DigestMonitor.java

**Files:**
- Create: `benchmarks/c-avrora/tools/normalize_events.py`
- Create: `benchmarks/c-avrora/tools/normalize_digest.py`
- Create: `benchmarks/c-avrora/tools/test_normalize_events.py`
- Create: `benchmarks/c-avrora/tools/test_normalize_digest.py`
- Create: `benchmarks/c-avrora/tools/DigestMonitor.java`
- Create: `benchmarks/c-avrora/tools/compile_digest_monitor.sh`

- [ ] **Step 1: Write `test_normalize_events.py`**

```python
"""Unit tests for normalize_events.py."""
import subprocess
import sys
from pathlib import Path

SCRIPT = Path(__file__).parent / "normalize_events.py"


def run(stdin: str) -> str:
    result = subprocess.run(
        [sys.executable, str(SCRIPT)],
        input=stdin,
        capture_output=True,
        text=True,
        check=True,
    )
    return result.stdout


def test_empty_input_produces_header_only():
    out = run("")
    lines = out.strip().splitlines()
    assert lines[0] == "# c-avrora tier-B event stream v1"
    assert lines[1] == "# fields: sim_time_ns mote_id event_type payload"
    assert len(lines) == 2


def test_canonicalizes_event_order_within_cycle():
    # Two events at the same sim_time, different motes: must sort by mote_id.
    raw = (
        "1000 mote=2 TIMER_FIRE timer=0\n"
        "1000 mote=0 GPIO_CHANGE port=PORTA val=0x01\n"
        "1000 mote=1 RADIO_TX bytes=4\n"
    )
    out = run(raw)
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == [
        "1000 0 GPIO_CHANGE port=PORTA,val=0x01",
        "1000 1 RADIO_TX bytes=4",
        "1000 2 TIMER_FIRE timer=0",
    ]


def test_rounds_floats_to_four_decimals():
    raw = "2000 mote=0 ADC_SAMPLE channel=0,value=1.23456789\n"
    out = run(raw)
    body = [ln for ln in out.splitlines() if not ln.startswith("#")]
    assert body == ["2000 0 ADC_SAMPLE channel=0,value=1.2346"]
```

- [ ] **Step 2: Run it and watch it fail**

```bash
cd benchmarks/c-avrora/tools
python3 -m pytest test_normalize_events.py -v
```
Expected: FAIL — module missing.

- [ ] **Step 3: Implement `normalize_events.py`**

```python
#!/usr/bin/env python3
"""normalize_events.py — canonicalize tier-B event streams.

Output format:
    # c-avrora tier-B event stream v1
    # fields: sim_time_ns mote_id event_type payload
    <sim_time_ns> <mote_id> <event_type> <payload>

Within a single sim_time_ns cycle, events are sorted by
(mote_id, event_type, payload) to cancel any non-determinism in
the raw emitter's ordering.

Payloads are key=value pairs joined by commas, with floats rounded
to 4 decimal places.
"""

from __future__ import annotations

import re
import sys
from typing import Iterable

HEADER = [
    "# c-avrora tier-B event stream v1",
    "# fields: sim_time_ns mote_id event_type payload",
]

JVM_PREFIX = re.compile(r"^(?:\[[^\]]*\]\s*)+")

# Raw line format we accept from avrora's monitors:
#   <sim_time_ns> mote=<id> <EVENT_TYPE> <k=v,k=v...>
LINE = re.compile(
    r"^\s*(\d+)\s+mote=(\d+)\s+([A-Z_]+)\s+(.*?)\s*$"
)

FLOAT_IN_PAYLOAD = re.compile(r"(-?\d+\.\d+)")


def round_floats(payload: str) -> str:
    def repl(m: re.Match[str]) -> str:
        return f"{float(m.group(1)):.4f}"
    return FLOAT_IN_PAYLOAD.sub(repl, payload)


def canonicalize_payload(payload: str) -> str:
    # Tokenize on whitespace, join with commas.
    tokens = [t for t in re.split(r"\s+", payload) if t]
    return ",".join(tokens) if "," not in payload else re.sub(r"\s*,\s*", ",", payload)


def normalize_body(lines: Iterable[str]) -> list[str]:
    rows: list[tuple[int, int, str, str]] = []
    for raw in lines:
        stripped = JVM_PREFIX.sub("", raw).rstrip("\n")
        if not stripped or stripped.startswith("#"):
            continue
        m = LINE.match(stripped)
        if not m:
            continue
        t_ns, mote, etype, payload = m.groups()
        rows.append((int(t_ns), int(mote), etype, round_floats(canonicalize_payload(payload))))

    rows.sort()
    return [f"{t} {m} {et} {p}" for (t, m, et, p) in rows]


def main() -> int:
    out = list(HEADER) + normalize_body(sys.stdin)
    sys.stdout.write("\n".join(out) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 4: Run the events test, confirm it passes**

```bash
cd benchmarks/c-avrora/tools
chmod +x normalize_events.py
python3 -m pytest test_normalize_events.py -v
```
Expected: all 3 tests PASS.

- [ ] **Step 5: Write `test_normalize_digest.py`**

```python
"""Unit tests for normalize_digest.py."""
import subprocess
import sys
from pathlib import Path

SCRIPT = Path(__file__).parent / "normalize_digest.py"


def run(stdin: str) -> str:
    result = subprocess.run(
        [sys.executable, str(SCRIPT)],
        input=stdin,
        capture_output=True,
        text=True,
        check=True,
    )
    return result.stdout


def test_empty_input_produces_empty_digest():
    out = run("")
    assert out.strip().startswith("# c-avrora tier-C end-state digest v1")


def test_canonicalizes_mote_blocks():
    raw = """\
MOTE 1
  instructions_executed: 123456
  cycles_elapsed: 999999
  radio_tx_packets: 7
  radio_rx_packets: 3
  radio_collisions: 0
  final_pc: 0x0abc
  sreg: 0x20
  regfile_fnv1a: 0xdeadbeef
  sram_fnv1a: 0x12345678
  flash_fnv1a: 0xaaaaaaaa
MOTE 0
  instructions_executed: 111111
  cycles_elapsed: 888888
  radio_tx_packets: 4
  radio_rx_packets: 9
  radio_collisions: 1
  final_pc: 0x0123
  sreg: 0x00
  regfile_fnv1a: 0xcafebabe
  sram_fnv1a: 0x87654321
  flash_fnv1a: 0xbbbbbbbb
"""
    out = run(raw)
    # mote 0 should appear before mote 1 regardless of input order
    idx0 = out.find("mote 0:")
    idx1 = out.find("mote 1:")
    assert idx0 != -1 and idx1 != -1
    assert idx0 < idx1
    # Digest line exists and is stable-looking
    assert "combined_fnv1a:" in out
```

- [ ] **Step 6: Implement `normalize_digest.py`**

```python
#!/usr/bin/env python3
"""normalize_digest.py — canonicalize tier-C end-state digests.

Input is DigestMonitor.java output (or equivalent) in blocks of:

    MOTE <id>
      <key>: <value>
      ...

Output is:

    # c-avrora tier-C end-state digest v1
    mote <id>:
      <key>: <value>
      ...
    combined_fnv1a: 0x<hex>

Blocks are sorted by mote id. Within a block, keys appear in a fixed
canonical order regardless of input order. combined_fnv1a is computed
over the canonical output excluding the combined_fnv1a line itself.
"""

from __future__ import annotations

import re
import sys

CANONICAL_KEYS = [
    "instructions_executed",
    "cycles_elapsed",
    "radio_tx_packets",
    "radio_rx_packets",
    "radio_collisions",
    "final_pc",
    "sreg",
    "regfile_fnv1a",
    "sram_fnv1a",
    "flash_fnv1a",
]

HEADER = "# c-avrora tier-C end-state digest v1"

MOTE_HDR = re.compile(r"^\s*MOTE\s+(\d+)\s*$")
KV = re.compile(r"^\s*([a-z_]+)\s*:\s*(\S+)\s*$")


def fnv1a_hex(data: bytes) -> str:
    h = 0xcbf29ce484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return f"0x{h:016x}"


def main() -> int:
    motes: dict[int, dict[str, str]] = {}
    current: int | None = None

    for raw in sys.stdin:
        m = MOTE_HDR.match(raw)
        if m:
            current = int(m.group(1))
            motes.setdefault(current, {})
            continue
        if current is None:
            continue
        kv = KV.match(raw)
        if kv:
            motes[current][kv.group(1)] = kv.group(2)

    out_lines = [HEADER]
    for mote_id in sorted(motes):
        out_lines.append(f"mote {mote_id}:")
        fields = motes[mote_id]
        for key in CANONICAL_KEYS:
            val = fields.get(key, "0")
            out_lines.append(f"  {key}: {val}")

    body = "\n".join(out_lines) + "\n"
    out_lines.append(f"combined_fnv1a: {fnv1a_hex(body.encode('utf-8'))}")

    sys.stdout.write("\n".join(out_lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
```

- [ ] **Step 7: Run the digest test and confirm it passes**

```bash
cd benchmarks/c-avrora/tools
chmod +x normalize_digest.py
python3 -m pytest test_normalize_digest.py -v
```
Expected: 2 tests PASS.

- [ ] **Step 8: Write `DigestMonitor.java`**

`benchmarks/c-avrora/tools/DigestMonitor.java`:
```java
// DigestMonitor.java — small custom avrora Monitor that dumps the tier-C
// fields needed by c-avrora's end-state digest, at the end of the simulation.
//
// Compile with tools/compile_digest_monitor.sh, then invoke as
//     avrora.Main -monitors=... -class-path=scratch/classes ...
// (or by attaching via -monitors=digest once registered; see README).
//
// This file is intentionally minimal and does not depend on private avrora
// APIs: it uses the public Monitor + Simulator interfaces.

package cavrora;

import avrora.sim.Simulator;
import avrora.sim.mcu.Microcontroller;
import avrora.monitors.Monitor;
import avrora.monitors.MonitorFactory;
import cck.util.Option;

public class DigestMonitor extends MonitorFactory {
    public DigestMonitor() {
        super("c-avrora end-state digest monitor");
    }

    @Override
    public Monitor newMonitor(Simulator sim) {
        return new Mon(sim);
    }

    private static final class Mon implements Monitor {
        private final Simulator sim;
        Mon(Simulator s) { this.sim = s; }

        @Override
        public void report() {
            Microcontroller mcu = sim.getMicrocontroller();
            int id = sim.getID();
            long cycles = sim.getState().getCycles();
            int pc = sim.getState().getPC();
            int sreg = sim.getState().getSREG() & 0xFF;

            // Register file hash
            long regfile = fnv1a64Init();
            for (int r = 0; r < 32; r++) {
                regfile = fnv1a64Update(regfile, (byte) sim.getState().getRegisterByte(r));
            }

            // SRAM hash (mapped data memory 0x100..0x10FF on ATmega128).
            long sram = fnv1a64Init();
            for (int a = 0x100; a < 0x1100; a++) {
                sram = fnv1a64Update(sram, (byte) sim.getState().getDataByte(a));
            }

            // Flash hash — program memory, first 128 KB.
            long flash = fnv1a64Init();
            int flashSize = mcu.getHardwareRegister("flash-size") != null
                ? (int) mcu.getHardwareRegister("flash-size").read() : 0x20000;
            for (int a = 0; a < flashSize; a++) {
                flash = fnv1a64Update(flash, (byte) sim.getState().getProgramByte(a));
            }

            StringBuilder sb = new StringBuilder();
            sb.append("MOTE ").append(id).append('\n');
            sb.append("  instructions_executed: ").append(cycles).append('\n');
            sb.append("  cycles_elapsed: ").append(cycles).append('\n');
            sb.append("  radio_tx_packets: 0\n");   // Filled in by CC1000 probe when available
            sb.append("  radio_rx_packets: 0\n");
            sb.append("  radio_collisions: 0\n");
            sb.append("  final_pc: 0x").append(Integer.toHexString(pc)).append('\n');
            sb.append("  sreg: 0x").append(Integer.toHexString(sreg)).append('\n');
            sb.append("  regfile_fnv1a: 0x").append(Long.toHexString(regfile)).append('\n');
            sb.append("  sram_fnv1a: 0x").append(Long.toHexString(sram)).append('\n');
            sb.append("  flash_fnv1a: 0x").append(Long.toHexString(flash)).append('\n');

            System.out.print(sb);
        }

        private static long fnv1a64Init() { return 0xcbf29ce484222325L; }
        private static long fnv1a64Update(long h, byte b) {
            h ^= (b & 0xffL);
            return h * 0x100000001b3L;
        }
    }
}
```

**Note:** The avrora MonitorFactory plug-in mechanism is version-dependent.
If the `MonitorFactory` signature above doesn't compile against
`avrora-cvs-20131011.jar` (Task P0-02 showed which classes are present),
fall back to a simpler path: skip registering as a pluggable monitor and
instead write a standalone main class that constructs an `avrora.sim.Simulator`
via `avrora.Main`'s public API and calls `report()` at end-of-sim. The
compile script in the next step logs any compilation error verbatim so the
engineer can adapt.

- [ ] **Step 9: Write `compile_digest_monitor.sh`**

```bash
#!/usr/bin/env bash
# compile_digest_monitor.sh — build DigestMonitor.java against the bundled
# avrora-cvs-20131011.jar. Outputs .class files under scratch/classes/.
set -euo pipefail

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
C_AVRORA="$( cd "$SCRIPT_DIR/.." && pwd )"
BENCH_ROOT="$( cd "$C_AVRORA/.." && pwd )"

JAR="$BENCH_ROOT/dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar"
OUT="$C_AVRORA/scratch/classes"

mkdir -p "$OUT"

echo "==> Compiling DigestMonitor.java against $JAR"
javac -cp "$JAR" -d "$OUT" "$SCRIPT_DIR/DigestMonitor.java"
echo "==> Wrote $OUT/cavrora/DigestMonitor.class"
```

- [ ] **Step 10: Make scripts executable, try compiling DigestMonitor**

```bash
cd benchmarks
chmod +x c-avrora/tools/compile_digest_monitor.sh
c-avrora/tools/compile_digest_monitor.sh 2>&1 | tee c-avrora/scratch/digest_monitor_compile.log
```

Expected: either a successful build (case A), or a javac error (case B). In
case B, read the errors and the note under `DigestMonitor.java`. If the API
signatures drift from what the source file assumes, rewrite DigestMonitor
to match the actual classes present in the jar — the Mon interface and
`Simulator.getState()` method names are stable across the avrora CVS
snapshots but return types may vary. **Do not proceed to step 11 until
`scratch/classes/cavrora/DigestMonitor.class` exists.**

- [ ] **Step 11: Commit**

```bash
cd benchmarks
git add c-avrora/tools/normalize_events.py c-avrora/tools/test_normalize_events.py \
        c-avrora/tools/normalize_digest.py c-avrora/tools/test_normalize_digest.py \
        c-avrora/tools/DigestMonitor.java c-avrora/tools/compile_digest_monitor.sh
git commit -m "feat(c-avrora): add event/digest normalizers and DigestMonitor.java"
```

---

### Task P0-08: Generate and commit goldens

**Files:**
- Create (via script): `benchmarks/c-avrora/golden/trace_CntToRfm_mote0.txt`
- Create (via script): `benchmarks/c-avrora/golden/trace_CntToRfm_mote1.txt`
- Create (via script): `benchmarks/c-avrora/golden/trace_RfmToLeds_mote2.txt`
- Create (via script): `benchmarks/c-avrora/golden/events_small.txt`
- Create (via script): `benchmarks/c-avrora/golden/events_default.txt`
- Create (via script): `benchmarks/c-avrora/golden/digest_small.txt`
- Create (via script): `benchmarks/c-avrora/golden/digest_default.txt`

- [ ] **Step 1: Run the generator**

```bash
cd benchmarks
c-avrora/tools/gen_goldens.sh 2>&1 | tee c-avrora/scratch/gen_goldens.log
```

Expected: the script prints `==> Tier A`, `==> Tier B`, `==> Tier C`, and
writes 7 files into `golden/`. Each file starts with its `# c-avrora tier-?`
header line. If any tier fails, diagnose before proceeding — these goldens
are the ground truth the C port is validated against.

- [ ] **Step 2: Sanity-check each golden file**

```bash
cd benchmarks/c-avrora
for f in golden/*.txt; do
    printf '\n=== %s ===\n' "$f"
    head -5 "$f"
    wc -l "$f"
done
```
Expected: each file has the canonical header, reasonable line counts
(trace files ≈ 10,002 lines each, event files ≈ hundreds to thousands,
digest files exactly one block per mote + header + combined_fnv1a).

- [ ] **Step 3: Commit**

```bash
cd benchmarks
git add c-avrora/golden/trace_CntToRfm_mote0.txt c-avrora/golden/trace_CntToRfm_mote1.txt \
        c-avrora/golden/trace_RfmToLeds_mote2.txt \
        c-avrora/golden/events_small.txt c-avrora/golden/events_default.txt \
        c-avrora/golden/digest_small.txt c-avrora/golden/digest_default.txt
git commit -m "feat(c-avrora): commit goldens for small and default presets"
```

---

### Task P0-09: Symbol sidecars for tracer

**Files:**
- Create: `benchmarks/c-avrora/symbols/gen_symbols.sh`
- Create: `benchmarks/c-avrora/symbols/CntToRfm.sym`
- Create: `benchmarks/c-avrora/symbols/RfmToLeds.sym`

- [ ] **Step 1: Check for an AVR objdump**

```bash
which avr-objdump || brew list avr-gcc 2>/dev/null || echo "avr-objdump not installed"
```
If `avr-objdump` is missing: `brew install avr-gcc` on macOS or
`apt install gcc-avr` on Linux. Do not proceed until it is installed.

- [ ] **Step 2: Write `gen_symbols.sh`**

`benchmarks/c-avrora/symbols/gen_symbols.sh`:
```bash
#!/usr/bin/env bash
# gen_symbols.sh — extract symbol tables from TinyOS ELFs into sidecar files.
# Output format: "0x<addr> <type> <name>" one per line, sorted by address.
set -euo pipefail

SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
C_AVRORA="$( cd "$SCRIPT_DIR/.." && pwd )"
BENCH_ROOT="$( cd "$C_AVRORA/.." && pwd )"

TINYOS="$BENCH_ROOT/dacapo-23.11-MR2-chopin/dat/avrora/tinyos"

for name in CntToRfm RfmToLeds; do
    elf="$TINYOS/${name}.elf"
    out="$SCRIPT_DIR/${name}.sym"
    avr-objdump -t "$elf" \
        | awk 'NF >= 6 && $1 ~ /^[0-9a-f]+$/ { printf "0x%s %s %s\n", $1, $3, $NF }' \
        | sort \
        > "$out"
    echo "wrote $out ($(wc -l < "$out") symbols)"
done
```

- [ ] **Step 3: Run it and commit outputs**

```bash
cd benchmarks
chmod +x c-avrora/symbols/gen_symbols.sh
c-avrora/symbols/gen_symbols.sh
head -5 c-avrora/symbols/CntToRfm.sym
head -5 c-avrora/symbols/RfmToLeds.sym
git add c-avrora/symbols/gen_symbols.sh c-avrora/symbols/CntToRfm.sym c-avrora/symbols/RfmToLeds.sym
git commit -m "feat(c-avrora): add AVR symbol sidecars for tracer"
```

---

## Phase 1: ELF loader + ISA decoder + interpreter core

### Task P1-01: Shared header, alloc_track, empty Makefile

**Files:**
- Create: `benchmarks/c-avrora/avrora.h`
- Create: `benchmarks/c-avrora/alloc_track.c`
- Create: `benchmarks/c-avrora/Makefile`

- [ ] **Step 1: Write `avrora.h` (shared declarations)**

`benchmarks/c-avrora/avrora.h`:
```c
#ifndef C_AVRORA_AVRORA_H
#define C_AVRORA_AVRORA_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----- Allocation tracking (convention copied from c-pmd). -----
 * Wrap every allocation site in TRACKED_* so --alloc-stats produces
 * the same kind of summary the other c-* ports already emit. */

extern long alloc_count, alloc_bytes, free_count;
extern int  track_allocs;
extern long alloc_by_bucket[8];

int avr_size_to_bucket(size_t sz);

static inline void *avr_tracked_malloc(size_t sz) {
    void *p = malloc(sz);
    if (track_allocs && p) {
        alloc_count++;
        alloc_bytes += (long) sz;
        alloc_by_bucket[avr_size_to_bucket(sz)]++;
    }
    return p;
}

static inline void *avr_tracked_calloc(size_t n, size_t sz) {
    void *p = calloc(n, sz);
    if (track_allocs && p) {
        size_t total = n * sz;
        alloc_count++;
        alloc_bytes += (long) total;
        alloc_by_bucket[avr_size_to_bucket(total)]++;
    }
    return p;
}

static inline void avr_tracked_free(void *p) {
    if (track_allocs && p) free_count++;
    free(p);
}

#define TRACKED_MALLOC(sz)     (track_allocs ? avr_tracked_malloc(sz) : malloc(sz))
#define TRACKED_CALLOC(n, sz)  (track_allocs ? avr_tracked_calloc((n), (sz)) : calloc((n), (sz)))
#define TRACKED_FREE(p)        (track_allocs ? avr_tracked_free((p)) : free((p)))

/* ----- ATmega128 layout constants (used across modules). ----- */
#define ATMEGA128_FLASH_BYTES   (128 * 1024)   /* 64K 16-bit words */
#define ATMEGA128_SRAM_BYTES    4096            /* 0x0100..0x10FF */
#define ATMEGA128_IO_BASE       0x0020
#define ATMEGA128_IO_SIZE       0x00E0          /* 0x0020..0x00FF */
#define ATMEGA128_SRAM_BASE     0x0100
#define ATMEGA128_DATA_BYTES    (ATMEGA128_SRAM_BASE + ATMEGA128_SRAM_BYTES)
#define ATMEGA128_REG_COUNT     32

#endif /* C_AVRORA_AVRORA_H */
```

- [ ] **Step 2: Write `alloc_track.c`**

`benchmarks/c-avrora/alloc_track.c`:
```c
#include "avrora.h"

long alloc_count = 0;
long alloc_bytes = 0;
long free_count  = 0;
int  track_allocs = 0;
long alloc_by_bucket[8] = {0};

int avr_size_to_bucket(size_t sz) {
    if (sz <= 16)   return 0;
    if (sz <= 32)   return 1;
    if (sz <= 64)   return 2;
    if (sz <= 128)  return 3;
    if (sz <= 256)  return 4;
    if (sz <= 1024) return 5;
    if (sz <= 4096) return 6;
    return 7;
}
```

- [ ] **Step 3: Write a minimal `Makefile`**

`benchmarks/c-avrora/Makefile`:
```make
# c-avrora Makefile — Phase 1 skeleton.
CC       ?= cc
CFLAGS   ?= -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes
LDFLAGS  ?=
LDLIBS   ?= -lm -lpthread

SRC_CORE = alloc_track.c
OBJ_CORE = $(SRC_CORE:.c=.o)

TESTS =

.PHONY: all test test-unit test-trace clean help

all: $(OBJ_CORE)

%.o: %.c avrora.h
	$(CC) $(CFLAGS) -c -o $@ $<

test-unit:
	@echo "no tests yet — Phase 1 tasks add them as modules land"

test-trace:
	@echo "test-trace requires ./avrora to exist (Task P1-12)"
	@exit 1

test: test-unit

clean:
	rm -f $(OBJ_CORE) $(TESTS) avrora

help:
	@echo "Targets: all test test-unit test-trace clean"
```

- [ ] **Step 4: Verify it builds**

```bash
cd benchmarks/c-avrora
make clean
make
ls alloc_track.o
```
Expected: `alloc_track.o` exists, no warnings.

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add c-avrora/avrora.h c-avrora/alloc_track.c c-avrora/Makefile
git commit -m "feat(c-avrora): Phase 1 — shared header, alloc_track, empty Makefile"
```

---

### Task P1-02: ELF loader — failing test for the header parser

**Files:**
- Create: `benchmarks/c-avrora/elf_loader.h`
- Create: `benchmarks/c-avrora/test_elf_loader_main.c`

- [ ] **Step 1: Declare the ELF loader interface**

`benchmarks/c-avrora/elf_loader.h`:
```c
#ifndef C_AVRORA_ELF_LOADER_H
#define C_AVRORA_ELF_LOADER_H

#include "avrora.h"

typedef struct {
    uint8_t  *flash;       /* ATMEGA128_FLASH_BYTES, owned */
    uint8_t  *sram_init;   /* ATMEGA128_SRAM_BYTES, owned — contents after reset */
    uint16_t  entry_pc;    /* word address of reset vector (typically 0) */
    size_t    flash_used;  /* highest flash byte written + 1 */
    size_t    data_size;   /* bytes of initialized .data copied into sram_init */
    size_t    bss_size;    /* bytes of .bss zero-fill within sram_init */
} elf_image_t;

/* Load an AVR ELF32 file. Returns 0 on success, nonzero on error.
 * On success, caller owns `*out` and must call elf_image_free. */
int elf_load(const char *path, elf_image_t *out, char *err, size_t errsz);
void elf_image_free(elf_image_t *img);

#endif /* C_AVRORA_ELF_LOADER_H */
```

- [ ] **Step 2: Write a failing unit test**

`benchmarks/c-avrora/test_elf_loader_main.c`:
```c
#include "elf_loader.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CHK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } \
} while (0)

int main(int argc, char **argv) {
    const char *elf = "../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf";
    if (argc > 1) elf = argv[1];

    elf_image_t img;
    char err[256] = {0};
    int rc = elf_load(elf, &img, err, sizeof err);
    CHK(rc == 0, err[0] ? err : "elf_load returned nonzero");
    CHK(img.flash != NULL, "flash not allocated");
    CHK(img.sram_init != NULL, "sram_init not allocated");
    CHK(img.entry_pc == 0, "entry_pc expected to be 0 (AVR reset vector)");
    CHK(img.flash_used > 0, "flash_used must be > 0 — no code loaded");
    CHK(img.flash_used < ATMEGA128_FLASH_BYTES, "flash_used larger than total flash");

    /* Interrupt vector table: first word at flash[0..1] must be a jmp/rjmp
     * to the reset handler. In AVR the first instruction at 0x0000 is
     * either rjmp (0xc0..) or jmp (0x940c/0x940d). */
    uint8_t lo = img.flash[0];
    uint8_t hi = img.flash[1];
    int is_rjmp = (hi & 0xF0) == 0xC0;
    int is_jmp  = (lo == 0x0C || lo == 0x0D) && (hi == 0x94);
    CHK(is_rjmp || is_jmp, "reset vector is not rjmp/jmp");

    elf_image_free(&img);
    fprintf(stderr, "test_elf_loader_main: OK\n");
    return 0;
}
```

- [ ] **Step 3: Add test target to Makefile**

Edit `benchmarks/c-avrora/Makefile`:
```make
TESTS = test_elf_loader_main

test_elf_loader_main: test_elf_loader_main.c elf_loader.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

test-unit: $(TESTS)
	@for t in $(TESTS); do echo "==> $$t"; ./$$t || exit 1; done
```
Replace the existing `test-unit:` rule with the two lines above (the `TESTS =` line too).

- [ ] **Step 4: Run it to verify failure**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: FAIL — `elf_loader.o` does not exist yet, linker error.

No commit yet — test and impl land together in the next task.

---

### Task P1-03: ELF loader — implementation

**Files:**
- Create: `benchmarks/c-avrora/elf_loader.c`

- [ ] **Step 1: Implement the hand-rolled ELF32 reader**

`benchmarks/c-avrora/elf_loader.c`:
```c
/* elf_loader.c — minimal ELF32 AVR loader.
 *
 * Parses just enough ELF to populate an elf_image_t:
 *   - ELF header (EI_MAG, EI_CLASS=32, EM_AVR)
 *   - Program header table (only PT_LOAD entries)
 *   - Copies each LOAD segment into flash[] at p_paddr, or into
 *     sram_init[] if p_vaddr falls in the AVR data space (>= 0x800000
 *     per the avr-gcc convention; bit 23 set).
 *
 * This is sufficient for the TinyOS ELFs DaCapo ships: they are statically
 * linked and have no relocations. The caller owns the returned buffers.
 */

#include "elf_loader.h"
#include <stdio.h>
#include <string.h>

#define EI_NIDENT 16
#define PT_LOAD   1
#define EM_AVR    83
#define ELFCLASS32 1

/* AVR data-space addresses have the high bit (bit 23 of a 24-bit load address)
 * set via the 0x800000 offset. See the avr-gcc binutils linker script. */
#define AVR_DATA_TAG 0x00800000u

typedef struct __attribute__((packed)) {
    uint8_t  e_ident[EI_NIDENT];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint32_t e_entry;
    uint32_t e_phoff;
    uint32_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf32_Ehdr;

typedef struct __attribute__((packed)) {
    uint32_t p_type;
    uint32_t p_offset;
    uint32_t p_vaddr;
    uint32_t p_paddr;
    uint32_t p_filesz;
    uint32_t p_memsz;
    uint32_t p_flags;
    uint32_t p_align;
} Elf32_Phdr;

static int fail(char *err, size_t errsz, const char *msg) {
    if (err && errsz) {
        snprintf(err, errsz, "%s", msg);
    }
    return -1;
}

int elf_load(const char *path, elf_image_t *out, char *err, size_t errsz) {
    memset(out, 0, sizeof *out);

    FILE *f = fopen(path, "rb");
    if (!f) return fail(err, errsz, "cannot open ELF file");

    Elf32_Ehdr eh;
    if (fread(&eh, sizeof eh, 1, f) != 1) {
        fclose(f);
        return fail(err, errsz, "short read on ELF header");
    }
    if (!(eh.e_ident[0] == 0x7f && eh.e_ident[1] == 'E' &&
          eh.e_ident[2] == 'L' && eh.e_ident[3] == 'F')) {
        fclose(f);
        return fail(err, errsz, "not an ELF file");
    }
    if (eh.e_ident[4] != ELFCLASS32) {
        fclose(f);
        return fail(err, errsz, "not ELF32");
    }
    if (eh.e_machine != EM_AVR) {
        fclose(f);
        return fail(err, errsz, "not EM_AVR");
    }
    if (eh.e_phentsize < sizeof(Elf32_Phdr)) {
        fclose(f);
        return fail(err, errsz, "unexpected phentsize");
    }

    out->flash     = (uint8_t *) TRACKED_CALLOC(1, ATMEGA128_FLASH_BYTES);
    out->sram_init = (uint8_t *) TRACKED_CALLOC(1, ATMEGA128_SRAM_BYTES);
    if (!out->flash || !out->sram_init) {
        fclose(f);
        elf_image_free(out);
        return fail(err, errsz, "oom allocating flash/sram");
    }
    out->entry_pc = (uint16_t) (eh.e_entry / 2); /* AVR PC is word-addressed */

    Elf32_Phdr ph;
    for (unsigned i = 0; i < eh.e_phnum; i++) {
        if (fseek(f, (long)(eh.e_phoff + i * (uint32_t)eh.e_phentsize), SEEK_SET) != 0) {
            fclose(f); elf_image_free(out);
            return fail(err, errsz, "seek phdr");
        }
        if (fread(&ph, sizeof ph, 1, f) != 1) {
            fclose(f); elf_image_free(out);
            return fail(err, errsz, "short read phdr");
        }
        if (ph.p_type != PT_LOAD || ph.p_filesz == 0) continue;

        uint32_t addr = ph.p_paddr;
        int is_data = (ph.p_vaddr & AVR_DATA_TAG) != 0;

        if (is_data) {
            uint32_t sram_off = (ph.p_vaddr & ~AVR_DATA_TAG) - ATMEGA128_SRAM_BASE;
            if (sram_off + ph.p_filesz > ATMEGA128_SRAM_BYTES) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "data segment overflows SRAM");
            }
            if (fseek(f, (long)ph.p_offset, SEEK_SET) != 0 ||
                fread(out->sram_init + sram_off, ph.p_filesz, 1, f) != 1) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "read .data");
            }
            out->data_size += ph.p_filesz;
            /* .bss is p_memsz - p_filesz, already zero from calloc */
            out->bss_size += (size_t)(ph.p_memsz - ph.p_filesz);
        } else {
            if (addr + ph.p_filesz > ATMEGA128_FLASH_BYTES) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "text segment overflows flash");
            }
            if (fseek(f, (long)ph.p_offset, SEEK_SET) != 0 ||
                fread(out->flash + addr, ph.p_filesz, 1, f) != 1) {
                fclose(f); elf_image_free(out);
                return fail(err, errsz, "read .text");
            }
            size_t end = (size_t)addr + ph.p_filesz;
            if (end > out->flash_used) out->flash_used = end;
        }
    }

    fclose(f);
    return 0;
}

void elf_image_free(elf_image_t *img) {
    if (!img) return;
    TRACKED_FREE(img->flash);
    TRACKED_FREE(img->sram_init);
    img->flash = NULL;
    img->sram_init = NULL;
    img->flash_used = 0;
    img->data_size = 0;
    img->bss_size = 0;
    img->entry_pc = 0;
}
```

- [ ] **Step 2: Build and run the test**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: `test_elf_loader_main: OK`. If it fails, inspect the specific
assertion — most likely the AVR data-space tag constant (`AVR_DATA_TAG`)
may need adjusting if the binutils linker script differs.

- [ ] **Step 3: Commit**

```bash
cd benchmarks
git add c-avrora/elf_loader.h c-avrora/elf_loader.c c-avrora/test_elf_loader_main.c c-avrora/Makefile
git commit -m "feat(c-avrora): ELF32 AVR loader + unit test against CntToRfm.elf"
```

---

### Task P1-04: ISA decoder — header, stub, failing test

**Files:**
- Create: `benchmarks/c-avrora/avr_isa.h`
- Create: `benchmarks/c-avrora/avr_isa.c`
- Create: `benchmarks/c-avrora/test_avr_isa_main.c`

- [ ] **Step 1: Write `avr_isa.h`**

`benchmarks/c-avrora/avr_isa.h`:
```c
#ifndef C_AVRORA_AVR_ISA_H
#define C_AVRORA_AVR_ISA_H

#include "avrora.h"

/* Opcode family enum. One entry per decode group used by ATmega128.
 * Fuller semantics live in avr_interp.c. Keep this list in sync with
 * the big switch in avr_isa_decode. */
typedef enum {
    AVR_OP_UNKNOWN = 0,
    AVR_OP_NOP,
    AVR_OP_JMP,   AVR_OP_RJMP,
    AVR_OP_CALL,  AVR_OP_RCALL,
    AVR_OP_RET,   AVR_OP_RETI,
    AVR_OP_LDI,
    AVR_OP_MOV,
    AVR_OP_ADD,   AVR_OP_ADC,
    AVR_OP_SUB,   AVR_OP_SUBI, AVR_OP_SBC, AVR_OP_SBCI,
    AVR_OP_AND,   AVR_OP_ANDI,
    AVR_OP_OR,    AVR_OP_ORI,
    AVR_OP_EOR,
    AVR_OP_COM,   AVR_OP_NEG,
    AVR_OP_INC,   AVR_OP_DEC,
    AVR_OP_CP,    AVR_OP_CPC,  AVR_OP_CPI,
    AVR_OP_CPSE,
    AVR_OP_BREQ,  AVR_OP_BRNE, AVR_OP_BRCS, AVR_OP_BRCC,
    AVR_OP_BRMI,  AVR_OP_BRPL, AVR_OP_BRLT, AVR_OP_BRGE,
    AVR_OP_BRVS,  AVR_OP_BRVC, AVR_OP_BRHS, AVR_OP_BRHC,
    AVR_OP_BRTS,  AVR_OP_BRTC, AVR_OP_BRIE, AVR_OP_BRID,
    AVR_OP_LD_X,  AVR_OP_LD_XP, AVR_OP_LD_MX,
    AVR_OP_LD_Y,  AVR_OP_LD_YP, AVR_OP_LD_MY, AVR_OP_LDD_Y,
    AVR_OP_LD_Z,  AVR_OP_LD_ZP, AVR_OP_LD_MZ, AVR_OP_LDD_Z,
    AVR_OP_ST_X,  AVR_OP_ST_XP, AVR_OP_ST_MX,
    AVR_OP_ST_Y,  AVR_OP_ST_YP, AVR_OP_ST_MY, AVR_OP_STD_Y,
    AVR_OP_ST_Z,  AVR_OP_ST_ZP, AVR_OP_ST_MZ, AVR_OP_STD_Z,
    AVR_OP_LDS,   AVR_OP_STS,
    AVR_OP_LPM,   AVR_OP_LPM_Z, AVR_OP_LPM_ZP,
    AVR_OP_IN,    AVR_OP_OUT,
    AVR_OP_PUSH,  AVR_OP_POP,
    AVR_OP_SBR,   AVR_OP_CBR,
    AVR_OP_LSR,   AVR_OP_LSL, AVR_OP_ASR, AVR_OP_ROL, AVR_OP_ROR,
    AVR_OP_SWAP,
    AVR_OP_SBI,   AVR_OP_CBI,
    AVR_OP_SBIC,  AVR_OP_SBIS,
    AVR_OP_SBRC,  AVR_OP_SBRS,
    AVR_OP_BSET,  AVR_OP_BCLR,
    AVR_OP_BLD,   AVR_OP_BST,
    AVR_OP_MUL,   AVR_OP_MULS, AVR_OP_MULSU, AVR_OP_FMUL, AVR_OP_FMULS, AVR_OP_FMULSU,
    AVR_OP_MOVW,
    AVR_OP_ADIW,  AVR_OP_SBIW,
    AVR_OP_SLEEP,
    AVR_OP_WDR,
    AVR_OP_SEI,   AVR_OP_CLI,
    AVR_OP_ICALL, AVR_OP_IJMP,
    AVR_OP__COUNT
} avr_opcode_t;

typedef struct {
    avr_opcode_t op;
    uint16_t raw;       /* first 16-bit word */
    uint16_t raw_ext;   /* second word, for 2-word ops like JMP/CALL/LDS/STS */
    uint8_t  size;      /* 1 or 2 (16-bit words) */
    /* Operand slots (only the ones relevant to the opcode are populated): */
    uint8_t  rd;        /* destination register (0..31) */
    uint8_t  rr;        /* source register (0..31) */
    uint16_t k;         /* 8-bit, 12-bit, 16-bit, or 22-bit immediate / target */
    uint8_t  bit;       /* bit index for SBI/CBI/BLD/BST/... */
    int16_t  disp;      /* signed displacement for branches/LDD/STD */
} avr_insn_t;

/* Decode the 16-bit word at flash[pc_word*2], filling *out. Returns the
 * instruction size in 16-bit words (1 or 2). */
int avr_isa_decode(const uint8_t *flash, uint16_t pc_word, avr_insn_t *out);

/* Return a short, canonical mnemonic (e.g. "ldi", "add", "brne"). */
const char *avr_isa_mnemonic(avr_opcode_t op);

/* Render operands in canonical form into buf (e.g. "r16,0xff"). */
int avr_isa_format_operands(const avr_insn_t *ins, char *buf, size_t bufsz);

#endif /* C_AVRORA_AVR_ISA_H */
```

- [ ] **Step 2: Write a stub `avr_isa.c` that always returns AVR_OP_UNKNOWN**

`benchmarks/c-avrora/avr_isa.c`:
```c
#include "avr_isa.h"
#include <stdio.h>

int avr_isa_decode(const uint8_t *flash, uint16_t pc_word, avr_insn_t *out) {
    out->raw = (uint16_t)flash[pc_word*2] | ((uint16_t)flash[pc_word*2+1] << 8);
    out->raw_ext = 0;
    out->size = 1;
    out->op = AVR_OP_UNKNOWN;
    out->rd = out->rr = 0;
    out->k = 0;
    out->bit = 0;
    out->disp = 0;
    return 1;
}

const char *avr_isa_mnemonic(avr_opcode_t op) {
    (void) op;
    return "???";
}

int avr_isa_format_operands(const avr_insn_t *ins, char *buf, size_t bufsz) {
    return snprintf(buf, bufsz, "0x%04x", ins->raw);
}
```

- [ ] **Step 3: Write a failing test for a handful of canonical opcodes**

`benchmarks/c-avrora/test_avr_isa_main.c`:
```c
#include "avr_isa.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define CHK(cond, msg) do { \
    if (!(cond)) { fprintf(stderr, "FAIL: %s\n", msg); return 1; } \
} while (0)

static void put16(uint8_t *flash, uint16_t pc_word, uint16_t w) {
    flash[pc_word*2]     = (uint8_t)(w & 0xff);
    flash[pc_word*2 + 1] = (uint8_t)(w >> 8);
}

int main(void) {
    uint8_t flash[32] = {0};
    avr_insn_t ins;
    char buf[32];

    /* NOP = 0x0000 */
    put16(flash, 0, 0x0000);
    avr_isa_decode(flash, 0, &ins);
    CHK(ins.op == AVR_OP_NOP, "NOP decode");
    CHK(strcmp(avr_isa_mnemonic(ins.op), "nop") == 0, "NOP mnemonic");

    /* LDI r16, 0xFF  = 0xEFxx with xx encoding r16 + imm
     * LDI: 1110 KKKK dddd KKKK, d = r16..r31 (d register bits encode r-16)
     * r16 -> d=0 -> dddd=0000; 0xFF -> K=0xFF -> 1110 1111 0000 1111 = 0xEF0F */
    put16(flash, 0, 0xEF0F);
    avr_isa_decode(flash, 0, &ins);
    CHK(ins.op == AVR_OP_LDI, "LDI decode");
    CHK(ins.rd == 16, "LDI rd");
    CHK(ins.k == 0xFF, "LDI k");
    avr_isa_format_operands(&ins, buf, sizeof buf);
    CHK(strcmp(buf, "r16,0xff") == 0, buf);

    /* EOR r1, r1 = 0010 01rd dddd rrrr with d=1, r=1 → 0x2411 */
    put16(flash, 0, 0x2411);
    avr_isa_decode(flash, 0, &ins);
    CHK(ins.op == AVR_OP_EOR, "EOR decode");
    CHK(ins.rd == 1 && ins.rr == 1, "EOR operands");

    /* JMP 0x0056  (word address 0x2b) — 2-word instruction.
     * JMP: 1001 010k kkkk 110k  kkkk kkkk kkkk kkkk, 22-bit target k.
     * For k=0x0000002b, first word = 0x940c (upper 6 bits all zero),
     * second word = 0x002b. */
    put16(flash, 0, 0x940c);
    put16(flash, 1, 0x002b);
    int n = avr_isa_decode(flash, 0, &ins);
    CHK(n == 2, "JMP is 2-word");
    CHK(ins.op == AVR_OP_JMP, "JMP decode");
    CHK(ins.k == 0x002b, "JMP target");

    /* RJMP +0 = 0xC000 */
    put16(flash, 0, 0xC000);
    avr_isa_decode(flash, 0, &ins);
    CHK(ins.op == AVR_OP_RJMP, "RJMP decode");
    CHK(ins.disp == 0, "RJMP disp");

    /* OUT PORTA, r17 = 1011 1AAr rrrr AAAA, PORTA=0x1B, r17 → 0xBB1B
     * A = 0x1B = 011011; r=17 = 10001
     * 1011_1AA r rrrr AAAA
     *   bits:  10111 | 01 | 10001 | 1011 = 1011_1011_0001_1011 = 0xBB1B */
    put16(flash, 0, 0xBB1B);
    avr_isa_decode(flash, 0, &ins);
    CHK(ins.op == AVR_OP_OUT, "OUT decode");
    CHK(ins.rr == 17, "OUT rr");
    CHK(ins.k == 0x1B, "OUT io addr");

    fprintf(stderr, "test_avr_isa_main: OK\n");
    return 0;
}
```

- [ ] **Step 4: Wire the test into the Makefile**

Edit `benchmarks/c-avrora/Makefile`:
```make
TESTS = test_elf_loader_main test_avr_isa_main

test_avr_isa_main: test_avr_isa_main.c avr_isa.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
```

- [ ] **Step 5: Run the test — verify it fails with the stub**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: FAIL — every opcode decode returns AVR_OP_UNKNOWN, first CHK
"NOP decode" fails.

No commit yet.

---

### Task P1-05: ISA decoder — implementation (all opcode families)

**Files:**
- Modify: `benchmarks/c-avrora/avr_isa.c`

- [ ] **Step 1: Rewrite `avr_isa.c` with full decode**

`benchmarks/c-avrora/avr_isa.c` (replace the stub with):
```c
/* avr_isa.c — decode one 16-bit AVR instruction word into an avr_insn_t.
 *
 * Opcode patterns come from the Atmel AVR Instruction Set Manual, matched
 * against avrora's own `avrora.arch.avr.AVRDisassembler` for ties. The
 * match order matters: more-specific patterns must be tested before the
 * broader masks they fall under.
 */

#include "avr_isa.h"
#include <stdio.h>

static inline uint16_t rd_ldi(uint16_t w) { return 16 + ((w >> 4) & 0x0F); }
static inline uint16_t k_ldi(uint16_t w) {
    return (uint16_t)(((w >> 4) & 0xF0) | (w & 0x0F));
}

static int decode_2word_jmp_or_call(const uint8_t *flash, uint16_t pc,
                                    uint16_t w, avr_insn_t *out) {
    /* JMP:  1001 010k kkkk 110k | kkkk kkkk kkkk kkkk */
    /* CALL: 1001 010k kkkk 111k | kkkk kkkk kkkk kkkk */
    uint16_t ext = (uint16_t)flash[(pc+1)*2] | ((uint16_t)flash[(pc+1)*2+1] << 8);
    uint32_t k = ((uint32_t)((w >> 3) & 0x3E) << 16) |
                 ((uint32_t)(w & 0x01) << 16) |
                 (uint32_t)ext;
    out->raw_ext = ext;
    out->size = 2;
    out->k = (uint16_t)k;  /* low 16 bits; small firmwares use <64K words */
    if ((w & 0xFE0E) == 0x940C) { out->op = AVR_OP_JMP;  return 2; }
    if ((w & 0xFE0E) == 0x940E) { out->op = AVR_OP_CALL; return 2; }
    return -1;
}

int avr_isa_decode(const uint8_t *flash, uint16_t pc_word, avr_insn_t *out) {
    uint16_t w = (uint16_t)flash[pc_word*2] | ((uint16_t)flash[pc_word*2+1] << 8);
    out->raw = w;
    out->raw_ext = 0;
    out->size = 1;
    out->op = AVR_OP_UNKNOWN;
    out->rd = out->rr = 0;
    out->k = 0;
    out->bit = 0;
    out->disp = 0;

    /* ----- 16-bit no-operand encodings ----- */
    if (w == 0x0000) { out->op = AVR_OP_NOP;  return 1; }
    if (w == 0x9508) { out->op = AVR_OP_RET;  return 1; }
    if (w == 0x9518) { out->op = AVR_OP_RETI; return 1; }
    if (w == 0x9588) { out->op = AVR_OP_SLEEP; return 1; }
    if (w == 0x95A8) { out->op = AVR_OP_WDR;  return 1; }
    if (w == 0x9478) { out->op = AVR_OP_SEI;  return 1; }
    if (w == 0x94F8) { out->op = AVR_OP_CLI;  return 1; }
    if (w == 0x9409) { out->op = AVR_OP_IJMP; return 1; }
    if (w == 0x9509) { out->op = AVR_OP_ICALL; return 1; }

    /* ----- MOVW Rd+1:Rd, Rr+1:Rr — 0000 0001 dddd rrrr ----- */
    if ((w & 0xFF00) == 0x0100) {
        out->op = AVR_OP_MOVW;
        out->rd = (uint8_t)(((w >> 4) & 0x0F) * 2);
        out->rr = (uint8_t)((w & 0x0F) * 2);
        return 1;
    }

    /* ----- MUL Rd, Rr — 1001 11rd dddd rrrr ----- */
    if ((w & 0xFC00) == 0x9C00) {
        out->op = AVR_OP_MUL;
        out->rd = (uint8_t)((w >> 4) & 0x1F);
        out->rr = (uint8_t)(((w >> 5) & 0x10) | (w & 0x0F));
        return 1;
    }

    /* ----- ADD/ADC/SUB/SBC/AND/OR/EOR/CP/CPC/CPSE/MOV : 00xxxx ----- */
    {
        uint8_t rd = (uint8_t)((w >> 4) & 0x1F);
        uint8_t rr = (uint8_t)(((w >> 5) & 0x10) | (w & 0x0F));
        switch (w & 0xFC00) {
            case 0x0C00: out->op = AVR_OP_ADD;  out->rd=rd; out->rr=rr; return 1;
            case 0x1C00: out->op = AVR_OP_ADC;  out->rd=rd; out->rr=rr; return 1;
            case 0x1800: out->op = AVR_OP_SUB;  out->rd=rd; out->rr=rr; return 1;
            case 0x0800: out->op = AVR_OP_SBC;  out->rd=rd; out->rr=rr; return 1;
            case 0x2000: out->op = AVR_OP_AND;  out->rd=rd; out->rr=rr; return 1;
            case 0x2800: out->op = AVR_OP_OR;   out->rd=rd; out->rr=rr; return 1;
            case 0x2400: out->op = AVR_OP_EOR;  out->rd=rd; out->rr=rr; return 1;
            case 0x1400: out->op = AVR_OP_CP;   out->rd=rd; out->rr=rr; return 1;
            case 0x0400: out->op = AVR_OP_CPC;  out->rd=rd; out->rr=rr; return 1;
            case 0x1000: out->op = AVR_OP_CPSE; out->rd=rd; out->rr=rr; return 1;
            case 0x2C00: out->op = AVR_OP_MOV;  out->rd=rd; out->rr=rr; return 1;
        }
    }

    /* ----- Immediate-with-upper-half-reg (Rd = r16..r31): 0x3000, 0x4000,
     *      0x5000, 0x6000, 0x7000, 0xE000, 0xA000 (LDS/STS direct) ----- */
    switch (w & 0xF000) {
        case 0xE000: out->op = AVR_OP_LDI;  out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x3000: out->op = AVR_OP_CPI;  out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x4000: out->op = AVR_OP_SBCI; out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x5000: out->op = AVR_OP_SUBI; out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x6000: out->op = AVR_OP_ORI;  out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
        case 0x7000: out->op = AVR_OP_ANDI; out->rd = (uint8_t)rd_ldi(w); out->k = k_ldi(w); return 1;
    }

    /* ----- IN / OUT : 1011 xAAd dddd AAAA ----- */
    if ((w & 0xF800) == 0xB000) {
        out->op = AVR_OP_IN;
        out->rd = (uint8_t)((w >> 4) & 0x1F);
        out->k  = (uint16_t)(((w >> 5) & 0x30) | (w & 0x0F));
        return 1;
    }
    if ((w & 0xF800) == 0xB800) {
        out->op = AVR_OP_OUT;
        out->rr = (uint8_t)((w >> 4) & 0x1F);
        out->k  = (uint16_t)(((w >> 5) & 0x30) | (w & 0x0F));
        return 1;
    }

    /* ----- RJMP / RCALL : 1100 kkkk kkkk kkkk / 1101 kkkk kkkk kkkk ----- */
    if ((w & 0xF000) == 0xC000) {
        out->op = AVR_OP_RJMP;
        int16_t disp = (int16_t)(w & 0x0FFF);
        if (disp & 0x0800) disp |= (int16_t)0xF000;
        out->disp = disp;
        return 1;
    }
    if ((w & 0xF000) == 0xD000) {
        out->op = AVR_OP_RCALL;
        int16_t disp = (int16_t)(w & 0x0FFF);
        if (disp & 0x0800) disp |= (int16_t)0xF000;
        out->disp = disp;
        return 1;
    }

    /* ----- Branches BRBS/BRBC : 1111 0skk kkkk ksss (7-bit signed offset) ----- */
    if ((w & 0xF800) == 0xF000) {
        int16_t d = (int16_t)((w >> 3) & 0x7F);
        if (d & 0x40) d |= (int16_t)0xFF80;
        uint8_t s = (uint8_t)(w & 0x07);
        out->disp = d;
        switch (s) {
            case 0: out->op = AVR_OP_BRCS; return 1;   /* C set = BRLO */
            case 1: out->op = AVR_OP_BREQ; return 1;
            case 2: out->op = AVR_OP_BRMI; return 1;
            case 3: out->op = AVR_OP_BRVS; return 1;
            case 4: out->op = AVR_OP_BRLT; return 1;
            case 5: out->op = AVR_OP_BRHS; return 1;
            case 6: out->op = AVR_OP_BRTS; return 1;
            case 7: out->op = AVR_OP_BRIE; return 1;
        }
    }
    if ((w & 0xF800) == 0xF400) {
        int16_t d = (int16_t)((w >> 3) & 0x7F);
        if (d & 0x40) d |= (int16_t)0xFF80;
        uint8_t s = (uint8_t)(w & 0x07);
        out->disp = d;
        switch (s) {
            case 0: out->op = AVR_OP_BRCC; return 1;   /* C clear = BRSH */
            case 1: out->op = AVR_OP_BRNE; return 1;
            case 2: out->op = AVR_OP_BRPL; return 1;
            case 3: out->op = AVR_OP_BRVC; return 1;
            case 4: out->op = AVR_OP_BRGE; return 1;
            case 5: out->op = AVR_OP_BRHC; return 1;
            case 6: out->op = AVR_OP_BRTC; return 1;
            case 7: out->op = AVR_OP_BRID; return 1;
        }
    }

    /* ----- PUSH / POP : 1001 001d dddd 1111 / 1001 000d dddd 1111 ----- */
    if ((w & 0xFE0F) == 0x920F) { out->op = AVR_OP_PUSH; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900F) { out->op = AVR_OP_POP;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- LD/ST X/Y/Z (immediate variants: LDD/STD Y+q, Z+q) ----- */
    if ((w & 0xFE0F) == 0x900C) { out->op = AVR_OP_LD_X;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900D) { out->op = AVR_OP_LD_XP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900E) { out->op = AVR_OP_LD_MX; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8008) { out->op = AVR_OP_LD_Y;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9009) { out->op = AVR_OP_LD_YP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x900A) { out->op = AVR_OP_LD_MY; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8000) { out->op = AVR_OP_LD_Z;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9001) { out->op = AVR_OP_LD_ZP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9002) { out->op = AVR_OP_LD_MZ; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    if ((w & 0xFE0F) == 0x920C) { out->op = AVR_OP_ST_X;  out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x920D) { out->op = AVR_OP_ST_XP; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x920E) { out->op = AVR_OP_ST_MX; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8208) { out->op = AVR_OP_ST_Y;  out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9209) { out->op = AVR_OP_ST_YP; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x920A) { out->op = AVR_OP_ST_MY; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x8200) { out->op = AVR_OP_ST_Z;  out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9201) { out->op = AVR_OP_ST_ZP; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9202) { out->op = AVR_OP_ST_MZ; out->rr = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- LDD Y+q / STD Y+q: 10q0 qq0d dddd 1qqq ----- */
    if ((w & 0xD208) == 0x8008) {
        uint8_t rd = (uint8_t)((w >> 4) & 0x1F);
        uint16_t q = (uint16_t)(((w >> 8) & 0x20) | ((w >> 7) & 0x18) | (w & 0x07));
        out->rd = rd; out->k = q;
        out->op = (w & 0x0200) ? AVR_OP_STD_Y : AVR_OP_LDD_Y;
        if (out->op == AVR_OP_STD_Y) { out->rr = rd; }
        return 1;
    }
    /* ----- LDD Z+q / STD Z+q: 10q0 qq0d dddd 0qqq ----- */
    if ((w & 0xD208) == 0x8000) {
        uint8_t rd = (uint8_t)((w >> 4) & 0x1F);
        uint16_t q = (uint16_t)(((w >> 8) & 0x20) | ((w >> 7) & 0x18) | (w & 0x07));
        out->rd = rd; out->k = q;
        out->op = (w & 0x0200) ? AVR_OP_STD_Z : AVR_OP_LDD_Z;
        if (out->op == AVR_OP_STD_Z) { out->rr = rd; }
        return 1;
    }

    /* ----- LDS / STS (2-word) : 1001 00[01] dddd 0000 | k k ----- */
    if ((w & 0xFE0F) == 0x9000) {
        out->op = AVR_OP_LDS; out->rd = (uint8_t)((w>>4)&0x1F);
        out->raw_ext = (uint16_t)flash[(pc_word+1)*2] | ((uint16_t)flash[(pc_word+1)*2+1] << 8);
        out->k = out->raw_ext; out->size = 2; return 2;
    }
    if ((w & 0xFE0F) == 0x9200) {
        out->op = AVR_OP_STS; out->rr = (uint8_t)((w>>4)&0x1F);
        out->raw_ext = (uint16_t)flash[(pc_word+1)*2] | ((uint16_t)flash[(pc_word+1)*2+1] << 8);
        out->k = out->raw_ext; out->size = 2; return 2;
    }

    /* ----- LPM ----- */
    if (w == 0x95C8) { out->op = AVR_OP_LPM; out->rd = 0; return 1; }
    if ((w & 0xFE0F) == 0x9004) { out->op = AVR_OP_LPM_Z;  out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9005) { out->op = AVR_OP_LPM_ZP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- INC/DEC/COM/NEG/LSR/ASR/ROR/SWAP : 1001 010d dddd xxxx ----- */
    if ((w & 0xFE0F) == 0x9403) { out->op = AVR_OP_INC; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x940A) { out->op = AVR_OP_DEC; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9400) { out->op = AVR_OP_COM; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9401) { out->op = AVR_OP_NEG; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9406) { out->op = AVR_OP_LSR; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9405) { out->op = AVR_OP_ASR; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9407) { out->op = AVR_OP_ROR; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }
    if ((w & 0xFE0F) == 0x9402) { out->op = AVR_OP_SWAP; out->rd = (uint8_t)((w>>4)&0x1F); return 1; }

    /* ----- SBI/CBI/SBIC/SBIS : 1001 10xx AAAAA bbb ----- */
    if ((w & 0xFF00) == 0x9A00) { out->op = AVR_OP_SBI;  out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFF00) == 0x9800) { out->op = AVR_OP_CBI;  out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFF00) == 0x9900) { out->op = AVR_OP_SBIC; out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFF00) == 0x9B00) { out->op = AVR_OP_SBIS; out->k = (w>>3)&0x1F; out->bit = w&0x07; return 1; }

    /* ----- SBRC / SBRS : 1111 110r rrrr 0bbb / 1111 111r rrrr 0bbb ----- */
    if ((w & 0xFE08) == 0xFC00) { out->op = AVR_OP_SBRC; out->rr = (w>>4)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFE08) == 0xFE00) { out->op = AVR_OP_SBRS; out->rr = (w>>4)&0x1F; out->bit = w&0x07; return 1; }

    /* ----- BLD / BST : 1111 100r rrrr 0bbb / 1111 101r rrrr 0bbb ----- */
    if ((w & 0xFE08) == 0xF800) { out->op = AVR_OP_BLD; out->rd = (w>>4)&0x1F; out->bit = w&0x07; return 1; }
    if ((w & 0xFE08) == 0xFA00) { out->op = AVR_OP_BST; out->rd = (w>>4)&0x1F; out->bit = w&0x07; return 1; }

    /* ----- ADIW / SBIW : 1001 0110/0111 KKdd KKKK ----- */
    if ((w & 0xFF00) == 0x9600) {
        out->op = AVR_OP_ADIW;
        out->rd = (uint8_t)(24 + ((w >> 4) & 0x03) * 2);
        out->k  = (uint16_t)(((w >> 2) & 0x30) | (w & 0x0F));
        return 1;
    }
    if ((w & 0xFF00) == 0x9700) {
        out->op = AVR_OP_SBIW;
        out->rd = (uint8_t)(24 + ((w >> 4) & 0x03) * 2);
        out->k  = (uint16_t)(((w >> 2) & 0x30) | (w & 0x0F));
        return 1;
    }

    /* ----- MULS / MULSU / FMUL / FMULS / FMULSU ----- */
    if ((w & 0xFF00) == 0x0200) { out->op = AVR_OP_MULS; out->rd = (uint8_t)(16 + ((w>>4)&0x0F)); out->rr = (uint8_t)(16 + (w&0x0F)); return 1; }
    if ((w & 0xFF88) == 0x0300) { out->op = AVR_OP_MULSU; out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }
    if ((w & 0xFF88) == 0x0308) { out->op = AVR_OP_FMUL;  out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }
    if ((w & 0xFF88) == 0x0380) { out->op = AVR_OP_FMULS; out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }
    if ((w & 0xFF88) == 0x0388) { out->op = AVR_OP_FMULSU;out->rd = (uint8_t)(16 + ((w>>4)&0x07)); out->rr = (uint8_t)(16 + (w&0x07)); return 1; }

    /* ----- BSET / BCLR (SEx / CLx flag ops): 1001 0100 0sss 1000 / 1001 0100 1sss 1000 ----- */
    if ((w & 0xFF8F) == 0x9408) { out->op = AVR_OP_BSET; out->bit = (w >> 4) & 0x07; return 1; }
    if ((w & 0xFF8F) == 0x9488) { out->op = AVR_OP_BCLR; out->bit = (w >> 4) & 0x07; return 1; }

    /* ----- 2-word JMP / CALL (matched last among 0x94xx patterns) ----- */
    if ((w & 0xFE0C) == 0x940C) {
        int n = decode_2word_jmp_or_call(flash, pc_word, w, out);
        if (n > 0) return n;
    }

    /* ----- Fell through: unknown opcode. ----- */
    out->op = AVR_OP_UNKNOWN;
    return 1;
}

const char *avr_isa_mnemonic(avr_opcode_t op) {
    switch (op) {
        case AVR_OP_NOP: return "nop";
        case AVR_OP_JMP: return "jmp";
        case AVR_OP_RJMP: return "rjmp";
        case AVR_OP_CALL: return "call";
        case AVR_OP_RCALL: return "rcall";
        case AVR_OP_RET: return "ret";
        case AVR_OP_RETI: return "reti";
        case AVR_OP_LDI: return "ldi";
        case AVR_OP_MOV: return "mov";
        case AVR_OP_MOVW: return "movw";
        case AVR_OP_ADD: return "add";
        case AVR_OP_ADC: return "adc";
        case AVR_OP_SUB: return "sub";
        case AVR_OP_SUBI: return "subi";
        case AVR_OP_SBC: return "sbc";
        case AVR_OP_SBCI: return "sbci";
        case AVR_OP_AND: return "and";
        case AVR_OP_ANDI: return "andi";
        case AVR_OP_OR:  return "or";
        case AVR_OP_ORI: return "ori";
        case AVR_OP_EOR: return "eor";
        case AVR_OP_COM: return "com";
        case AVR_OP_NEG: return "neg";
        case AVR_OP_INC: return "inc";
        case AVR_OP_DEC: return "dec";
        case AVR_OP_CP:  return "cp";
        case AVR_OP_CPC: return "cpc";
        case AVR_OP_CPI: return "cpi";
        case AVR_OP_CPSE: return "cpse";
        case AVR_OP_BREQ: return "breq";
        case AVR_OP_BRNE: return "brne";
        case AVR_OP_BRCS: return "brcs";
        case AVR_OP_BRCC: return "brcc";
        case AVR_OP_BRMI: return "brmi";
        case AVR_OP_BRPL: return "brpl";
        case AVR_OP_BRLT: return "brlt";
        case AVR_OP_BRGE: return "brge";
        case AVR_OP_BRVS: return "brvs";
        case AVR_OP_BRVC: return "brvc";
        case AVR_OP_BRHS: return "brhs";
        case AVR_OP_BRHC: return "brhc";
        case AVR_OP_BRTS: return "brts";
        case AVR_OP_BRTC: return "brtc";
        case AVR_OP_BRIE: return "brie";
        case AVR_OP_BRID: return "brid";
        case AVR_OP_LD_X: case AVR_OP_LD_XP: case AVR_OP_LD_MX: return "ld";
        case AVR_OP_LD_Y: case AVR_OP_LD_YP: case AVR_OP_LD_MY: return "ld";
        case AVR_OP_LDD_Y: return "ldd";
        case AVR_OP_LD_Z: case AVR_OP_LD_ZP: case AVR_OP_LD_MZ: return "ld";
        case AVR_OP_LDD_Z: return "ldd";
        case AVR_OP_ST_X: case AVR_OP_ST_XP: case AVR_OP_ST_MX: return "st";
        case AVR_OP_ST_Y: case AVR_OP_ST_YP: case AVR_OP_ST_MY: return "st";
        case AVR_OP_STD_Y: return "std";
        case AVR_OP_ST_Z: case AVR_OP_ST_ZP: case AVR_OP_ST_MZ: return "st";
        case AVR_OP_STD_Z: return "std";
        case AVR_OP_LDS: return "lds";
        case AVR_OP_STS: return "sts";
        case AVR_OP_LPM: case AVR_OP_LPM_Z: case AVR_OP_LPM_ZP: return "lpm";
        case AVR_OP_IN:  return "in";
        case AVR_OP_OUT: return "out";
        case AVR_OP_PUSH: return "push";
        case AVR_OP_POP:  return "pop";
        case AVR_OP_LSR: return "lsr";
        case AVR_OP_LSL: return "lsl";
        case AVR_OP_ASR: return "asr";
        case AVR_OP_ROL: return "rol";
        case AVR_OP_ROR: return "ror";
        case AVR_OP_SWAP: return "swap";
        case AVR_OP_SBI: return "sbi";
        case AVR_OP_CBI: return "cbi";
        case AVR_OP_SBIC: return "sbic";
        case AVR_OP_SBIS: return "sbis";
        case AVR_OP_SBRC: return "sbrc";
        case AVR_OP_SBRS: return "sbrs";
        case AVR_OP_BSET: return "bset";
        case AVR_OP_BCLR: return "bclr";
        case AVR_OP_BLD:  return "bld";
        case AVR_OP_BST:  return "bst";
        case AVR_OP_MUL:  return "mul";
        case AVR_OP_MULS: return "muls";
        case AVR_OP_MULSU: return "mulsu";
        case AVR_OP_FMUL: return "fmul";
        case AVR_OP_FMULS: return "fmuls";
        case AVR_OP_FMULSU: return "fmulsu";
        case AVR_OP_ADIW: return "adiw";
        case AVR_OP_SBIW: return "sbiw";
        case AVR_OP_SLEEP: return "sleep";
        case AVR_OP_WDR: return "wdr";
        case AVR_OP_SEI: return "sei";
        case AVR_OP_CLI: return "cli";
        case AVR_OP_ICALL: return "icall";
        case AVR_OP_IJMP:  return "ijmp";
        default: return "???";
    }
}

int avr_isa_format_operands(const avr_insn_t *ins, char *buf, size_t bufsz) {
    switch (ins->op) {
        case AVR_OP_NOP: case AVR_OP_RET: case AVR_OP_RETI:
        case AVR_OP_SLEEP: case AVR_OP_WDR: case AVR_OP_SEI: case AVR_OP_CLI:
        case AVR_OP_ICALL: case AVR_OP_IJMP:
            return snprintf(buf, bufsz, " ");
        case AVR_OP_LDI: case AVR_OP_CPI: case AVR_OP_SUBI: case AVR_OP_SBCI:
        case AVR_OP_ORI: case AVR_OP_ANDI:
            return snprintf(buf, bufsz, "r%u,0x%02x", ins->rd, ins->k);
        case AVR_OP_ADD: case AVR_OP_ADC: case AVR_OP_SUB: case AVR_OP_SBC:
        case AVR_OP_AND: case AVR_OP_OR:  case AVR_OP_EOR: case AVR_OP_MOV:
        case AVR_OP_CP:  case AVR_OP_CPC: case AVR_OP_CPSE:
        case AVR_OP_MUL: case AVR_OP_MULS: case AVR_OP_MULSU:
        case AVR_OP_FMUL: case AVR_OP_FMULS: case AVR_OP_FMULSU:
            return snprintf(buf, bufsz, "r%u,r%u", ins->rd, ins->rr);
        case AVR_OP_JMP: case AVR_OP_CALL:
            return snprintf(buf, bufsz, "0x%04x", ins->k);
        case AVR_OP_RJMP: case AVR_OP_RCALL:
        case AVR_OP_BREQ: case AVR_OP_BRNE: case AVR_OP_BRCS: case AVR_OP_BRCC:
        case AVR_OP_BRMI: case AVR_OP_BRPL: case AVR_OP_BRLT: case AVR_OP_BRGE:
        case AVR_OP_BRVS: case AVR_OP_BRVC: case AVR_OP_BRHS: case AVR_OP_BRHC:
        case AVR_OP_BRTS: case AVR_OP_BRTC: case AVR_OP_BRIE: case AVR_OP_BRID:
            return snprintf(buf, bufsz, "%+d", ins->disp);
        case AVR_OP_IN:
            return snprintf(buf, bufsz, "r%u,0x%02x", ins->rd, ins->k);
        case AVR_OP_OUT:
            return snprintf(buf, bufsz, "0x%02x,r%u", ins->k, ins->rr);
        case AVR_OP_PUSH: case AVR_OP_POP:
        case AVR_OP_COM:  case AVR_OP_NEG: case AVR_OP_INC: case AVR_OP_DEC:
        case AVR_OP_LSR:  case AVR_OP_ASR: case AVR_OP_ROR: case AVR_OP_SWAP:
            return snprintf(buf, bufsz, "r%u", ins->rd);
        case AVR_OP_LD_X:  return snprintf(buf, bufsz, "r%u,X", ins->rd);
        case AVR_OP_LD_XP: return snprintf(buf, bufsz, "r%u,X+", ins->rd);
        case AVR_OP_LD_MX: return snprintf(buf, bufsz, "r%u,-X", ins->rd);
        case AVR_OP_LD_Y:  return snprintf(buf, bufsz, "r%u,Y", ins->rd);
        case AVR_OP_LD_YP: return snprintf(buf, bufsz, "r%u,Y+", ins->rd);
        case AVR_OP_LD_MY: return snprintf(buf, bufsz, "r%u,-Y", ins->rd);
        case AVR_OP_LDD_Y: return snprintf(buf, bufsz, "r%u,Y+%u", ins->rd, ins->k);
        case AVR_OP_LD_Z:  return snprintf(buf, bufsz, "r%u,Z", ins->rd);
        case AVR_OP_LD_ZP: return snprintf(buf, bufsz, "r%u,Z+", ins->rd);
        case AVR_OP_LD_MZ: return snprintf(buf, bufsz, "r%u,-Z", ins->rd);
        case AVR_OP_LDD_Z: return snprintf(buf, bufsz, "r%u,Z+%u", ins->rd, ins->k);
        case AVR_OP_ST_X:  return snprintf(buf, bufsz, "X,r%u", ins->rr);
        case AVR_OP_ST_XP: return snprintf(buf, bufsz, "X+,r%u", ins->rr);
        case AVR_OP_ST_MX: return snprintf(buf, bufsz, "-X,r%u", ins->rr);
        case AVR_OP_ST_Y:  return snprintf(buf, bufsz, "Y,r%u", ins->rr);
        case AVR_OP_ST_YP: return snprintf(buf, bufsz, "Y+,r%u", ins->rr);
        case AVR_OP_ST_MY: return snprintf(buf, bufsz, "-Y,r%u", ins->rr);
        case AVR_OP_STD_Y: return snprintf(buf, bufsz, "Y+%u,r%u", ins->k, ins->rr);
        case AVR_OP_ST_Z:  return snprintf(buf, bufsz, "Z,r%u", ins->rr);
        case AVR_OP_ST_ZP: return snprintf(buf, bufsz, "Z+,r%u", ins->rr);
        case AVR_OP_ST_MZ: return snprintf(buf, bufsz, "-Z,r%u", ins->rr);
        case AVR_OP_STD_Z: return snprintf(buf, bufsz, "Z+%u,r%u", ins->k, ins->rr);
        case AVR_OP_LDS:   return snprintf(buf, bufsz, "r%u,0x%04x", ins->rd, ins->k);
        case AVR_OP_STS:   return snprintf(buf, bufsz, "0x%04x,r%u", ins->k, ins->rr);
        case AVR_OP_LPM:   return snprintf(buf, bufsz, " ");
        case AVR_OP_LPM_Z: return snprintf(buf, bufsz, "r%u,Z", ins->rd);
        case AVR_OP_LPM_ZP:return snprintf(buf, bufsz, "r%u,Z+", ins->rd);
        case AVR_OP_SBI: case AVR_OP_CBI: case AVR_OP_SBIC: case AVR_OP_SBIS:
            return snprintf(buf, bufsz, "0x%02x,%u", ins->k, ins->bit);
        case AVR_OP_SBRC: case AVR_OP_SBRS:
            return snprintf(buf, bufsz, "r%u,%u", ins->rr, ins->bit);
        case AVR_OP_BLD: case AVR_OP_BST:
            return snprintf(buf, bufsz, "r%u,%u", ins->rd, ins->bit);
        case AVR_OP_BSET: case AVR_OP_BCLR:
            return snprintf(buf, bufsz, "%u", ins->bit);
        case AVR_OP_MOVW:
            return snprintf(buf, bufsz, "r%u:r%u,r%u:r%u", ins->rd+1, ins->rd, ins->rr+1, ins->rr);
        case AVR_OP_ADIW: case AVR_OP_SBIW:
            return snprintf(buf, bufsz, "r%u:r%u,0x%02x", ins->rd+1, ins->rd, ins->k);
        default:
            return snprintf(buf, bufsz, "0x%04x", ins->raw);
    }
}
```

- [ ] **Step 2: Run the ISA test and fix any mismatches**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: `test_avr_isa_main: OK`. If any specific test fails, the
failure message identifies which opcode family; fix the corresponding
pattern and rerun. Do not continue until all tests pass.

- [ ] **Step 3: Commit**

```bash
cd benchmarks
git add c-avrora/avr_isa.h c-avrora/avr_isa.c c-avrora/test_avr_isa_main.c c-avrora/Makefile
git commit -m "feat(c-avrora): AVR ISA decoder covering ATmega128 opcode families"
```

---

### Task P1-06: ATmega128 CPU state + logging I/O stub

**Files:**
- Create: `benchmarks/c-avrora/atmega128.h`
- Create: `benchmarks/c-avrora/atmega128.c`

- [ ] **Step 1: Write `atmega128.h`**

`benchmarks/c-avrora/atmega128.h`:
```c
#ifndef C_AVRORA_ATMEGA128_H
#define C_AVRORA_ATMEGA128_H

#include "avrora.h"

/* SREG bit indices. */
enum {
    SREG_C = 0, SREG_Z, SREG_N, SREG_V, SREG_S, SREG_H, SREG_T, SREG_I,
};

typedef struct {
    uint8_t  regs[ATMEGA128_REG_COUNT];  /* r0..r31 */
    uint8_t  sreg;                       /* status register */
    uint16_t pc;                         /* in words */
    uint16_t sp;                         /* 16-bit SP */
    uint8_t *flash;                      /* external, not owned */
    size_t   flash_used;
    uint8_t  data[ATMEGA128_DATA_BYTES]; /* 0x0000..0x10FF (I/O regs + SRAM) */
    uint64_t cycles;                     /* executed instruction count */
    /* I/O register access log for debugging — first N accesses only. */
    struct {
        uint16_t addr;
        uint8_t  val;
        uint8_t  is_write;
    } io_log[256];
    unsigned io_log_count;
} atmega128_t;

void atmega128_init(atmega128_t *cpu, uint8_t *flash, size_t flash_used,
                    const uint8_t *sram_init);

/* Read/write the data space (covers regs, I/O regs, SRAM). The CPU uses
 * these for LD/ST/IN/OUT/LDS/STS/PUSH/POP. I/O writes log the access into
 * cpu->io_log (truncated at 256 entries) so Phase 2 can see which registers
 * the firmware touches without a full peripheral implementation. */
uint8_t atmega128_data_read(atmega128_t *cpu, uint16_t addr);
void    atmega128_data_write(atmega128_t *cpu, uint16_t addr, uint8_t val);

/* Stack helpers. */
void    atmega128_push(atmega128_t *cpu, uint8_t v);
uint8_t atmega128_pop(atmega128_t *cpu);

/* Compute an fnv1a of the register file (for tracer output). */
uint32_t atmega128_regfile_fnv1a(const atmega128_t *cpu);

#endif
```

- [ ] **Step 2: Write `atmega128.c`**

`benchmarks/c-avrora/atmega128.c`:
```c
#include "atmega128.h"
#include <string.h>

void atmega128_init(atmega128_t *cpu, uint8_t *flash, size_t flash_used,
                    const uint8_t *sram_init) {
    memset(cpu, 0, sizeof *cpu);
    cpu->flash = flash;
    cpu->flash_used = flash_used;
    cpu->pc = 0;
    cpu->sp = ATMEGA128_DATA_BYTES - 1;   /* SP starts at RAMEND */
    cpu->sreg = 0;
    if (sram_init) {
        memcpy(cpu->data + ATMEGA128_SRAM_BASE, sram_init, ATMEGA128_SRAM_BYTES);
    }
}

uint8_t atmega128_data_read(atmega128_t *cpu, uint16_t addr) {
    if (addr < ATMEGA128_REG_COUNT) return cpu->regs[addr];
    if (addr >= ATMEGA128_IO_BASE && addr < ATMEGA128_SRAM_BASE) {
        /* Special: reading SREG returns the live copy. */
        if (addr == 0x5F) return cpu->sreg;
        if (addr == 0x5D) return (uint8_t)(cpu->sp & 0xFF);
        if (addr == 0x5E) return (uint8_t)(cpu->sp >> 8);
        if (cpu->io_log_count < 256) {
            cpu->io_log[cpu->io_log_count++] = (typeof(cpu->io_log[0])){addr, cpu->data[addr], 0};
        }
        return cpu->data[addr];
    }
    if (addr < ATMEGA128_DATA_BYTES) return cpu->data[addr];
    return 0;
}

void atmega128_data_write(atmega128_t *cpu, uint16_t addr, uint8_t val) {
    if (addr < ATMEGA128_REG_COUNT) { cpu->regs[addr] = val; return; }
    if (addr >= ATMEGA128_IO_BASE && addr < ATMEGA128_SRAM_BASE) {
        if (addr == 0x5F) { cpu->sreg = val; return; }
        if (addr == 0x5D) { cpu->sp = (uint16_t)((cpu->sp & 0xFF00) | val); return; }
        if (addr == 0x5E) { cpu->sp = (uint16_t)((cpu->sp & 0x00FF) | ((uint16_t)val << 8)); return; }
        if (cpu->io_log_count < 256) {
            cpu->io_log[cpu->io_log_count++] = (typeof(cpu->io_log[0])){addr, val, 1};
        }
        cpu->data[addr] = val;
        return;
    }
    if (addr < ATMEGA128_DATA_BYTES) cpu->data[addr] = val;
}

void atmega128_push(atmega128_t *cpu, uint8_t v) {
    if (cpu->sp < ATMEGA128_DATA_BYTES) cpu->data[cpu->sp] = v;
    cpu->sp--;
}

uint8_t atmega128_pop(atmega128_t *cpu) {
    cpu->sp++;
    return (cpu->sp < ATMEGA128_DATA_BYTES) ? cpu->data[cpu->sp] : 0;
}

uint32_t atmega128_regfile_fnv1a(const atmega128_t *cpu) {
    uint32_t h = 0x811c9dc5u;
    for (int i = 0; i < ATMEGA128_REG_COUNT; i++) {
        h ^= cpu->regs[i];
        h *= 0x01000193u;
    }
    return h;
}
```

- [ ] **Step 3: Add to the Makefile core sources**

Edit `benchmarks/c-avrora/Makefile` — change the `SRC_CORE` line to:
```make
SRC_CORE = alloc_track.c elf_loader.c avr_isa.c atmega128.c
```

- [ ] **Step 4: Build**

```bash
cd benchmarks/c-avrora
make clean && make
```
Expected: clean build, no warnings. `atmega128.o` and friends produced.

- [ ] **Step 5: Commit**

```bash
cd benchmarks
git add c-avrora/atmega128.h c-avrora/atmega128.c c-avrora/Makefile
git commit -m "feat(c-avrora): ATmega128 CPU state + logging I/O stub"
```

---

### Task P1-07: Interpreter core — header + failing test

**Files:**
- Create: `benchmarks/c-avrora/avr_interp.h`
- Create: `benchmarks/c-avrora/test_avr_interp_main.c`

- [ ] **Step 1: Write `avr_interp.h`**

```c
#ifndef C_AVRORA_AVR_INTERP_H
#define C_AVRORA_AVR_INTERP_H

#include "avr_isa.h"
#include "atmega128.h"

/* Execute the already-decoded instruction on cpu. Updates regs, PC, SREG,
 * cycles, and data memory. Returns the number of cycles the instruction
 * took (for the simple common subset: 1 for most, 2 for ADIW/SBIW/CALL/RET,
 * 3 for ICALL, 4 for CALL/JMP — matches Atmel instruction set manual). */
int avr_interp_exec(atmega128_t *cpu, const avr_insn_t *ins);

/* One "step" = decode + execute the instruction at cpu->pc. Convenience. */
int avr_interp_step(atmega128_t *cpu);

#endif
```

- [ ] **Step 2: Write a failing interpreter test**

`benchmarks/c-avrora/test_avr_interp_main.c`:
```c
#include "avr_interp.h"
#include "avr_isa.h"
#include <stdio.h>
#include <string.h>

#define CHK(c, m) do { if (!(c)) { fprintf(stderr,"FAIL: %s\n", m); return 1; } } while(0)

static void put16(uint8_t *f, uint16_t w, uint16_t v) {
    f[w*2] = v & 0xff; f[w*2+1] = v >> 8;
}

int main(void) {
    uint8_t flash[256] = {0};
    /* LDI r16, 0x2A ; LDI r17, 0x03 ; ADD r16, r17 ; NOP */
    put16(flash, 0, 0xE20A);  /* ldi r16,0x2a  → 0xE000 | (k_hi<<8) | (r<<4) | k_lo
                                  k=0x2a=0010_1010, r=0; high nib=0010, low nib=1010 -> 0xE20A */
    put16(flash, 1, 0xE013);  /* ldi r17,0x03  -> 0xE000 | rd=1 | k=0x03 -> 0xE013 */
    put16(flash, 2, 0x0F01);  /* add r16,r17   -> 0x0C00 | d=16 | r=17 -> 0x0F01 */
    put16(flash, 3, 0x0000);  /* nop */

    atmega128_t cpu;
    atmega128_init(&cpu, flash, sizeof flash, NULL);

    for (int i = 0; i < 4; i++) avr_interp_step(&cpu);

    CHK(cpu.regs[16] == 0x2D, "r16 should be 0x2A + 0x03 = 0x2D");
    CHK(cpu.regs[17] == 0x03, "r17 preserved");
    CHK(cpu.pc == 4, "pc should advance to 4 after four instructions");
    /* Z flag should be 0 since result is nonzero */
    CHK(((cpu.sreg >> SREG_Z) & 1) == 0, "Z flag should be clear");

    fprintf(stderr, "test_avr_interp_main: OK\n");
    return 0;
}
```

- [ ] **Step 3: Wire into Makefile**

Edit `benchmarks/c-avrora/Makefile`:
```make
TESTS = test_elf_loader_main test_avr_isa_main test_avr_interp_main

test_avr_interp_main: test_avr_interp_main.c avr_interp.o avr_isa.o atmega128.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
```

- [ ] **Step 4: Run and verify failure**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: FAIL — `avr_interp.o` missing.

---

### Task P1-08: Interpreter core — implementation (common subset)

**Files:**
- Create: `benchmarks/c-avrora/avr_interp.c`
- Modify: `benchmarks/c-avrora/Makefile` (add `avr_interp.c` to SRC_CORE)

**Scope note:** this task implements the **common subset** — enough opcodes
to boot TinyOS and execute the first 10K instructions of `CntToRfm.elf`.
Uncommon opcodes (FMUL, SWAP with edge-case SREG, CPSE with 2-word skip)
are stubbed to leave a clear "not implemented: <mnemonic>" log entry; the
Tier-A golden comparison will tell us if any of them are actually hit in the
first 10K instructions. If they are, fill them in and rerun.

- [ ] **Step 1: Write `avr_interp.c`**

The file is large; the structure is:

```c
/* avr_interp.c — execute one decoded AVR instruction against an ATmega128.
 *
 * Scope: the common subset of AVR opcodes needed to boot TinyOS and execute
 * the first 10K instructions of CntToRfm.elf / RfmToLeds.elf on an ATmega128.
 *
 * Any opcode not covered here falls through to a stub that logs "unimpl: %s"
 * and advances PC by 1 without touching state — the tier-A golden diff will
 * reveal any reachable unhandled opcode, and we fill it in on demand.
 */
#include "avr_interp.h"
#include <stdio.h>

static inline void set_bit(uint8_t *p, unsigned b, unsigned v) {
    *p = (uint8_t)((*p & ~(1u << b)) | ((v & 1u) << b));
}
static inline unsigned get_bit(uint8_t s, unsigned b) { return (s >> b) & 1u; }

static void update_flags_add(atmega128_t *cpu, uint8_t rd, uint8_t rr, uint8_t res) {
    unsigned H = ((rd & 0x0F) + (rr & 0x0F)) > 0x0F;
    unsigned C = ((unsigned)rd + (unsigned)rr) > 0xFF;
    unsigned V = ((rd ^ res) & (rr ^ res) & 0x80) != 0;
    unsigned N = (res & 0x80) != 0;
    unsigned Z = res == 0;
    unsigned S = N ^ V;
    set_bit(&cpu->sreg, SREG_H, H); set_bit(&cpu->sreg, SREG_C, C);
    set_bit(&cpu->sreg, SREG_V, V); set_bit(&cpu->sreg, SREG_N, N);
    set_bit(&cpu->sreg, SREG_Z, Z); set_bit(&cpu->sreg, SREG_S, S);
}
static void update_flags_sub(atmega128_t *cpu, uint8_t rd, uint8_t rr, uint8_t res, int keep_z) {
    unsigned H = (((rd & 0x0F) - (rr & 0x0F)) & 0x10) != 0;
    unsigned C = rd < rr;
    unsigned V = ((rd ^ rr) & (rd ^ res) & 0x80) != 0;
    unsigned N = (res & 0x80) != 0;
    unsigned Z = keep_z ? ((res == 0) && get_bit(cpu->sreg, SREG_Z)) : (res == 0);
    unsigned S = N ^ V;
    set_bit(&cpu->sreg, SREG_H, H); set_bit(&cpu->sreg, SREG_C, C);
    set_bit(&cpu->sreg, SREG_V, V); set_bit(&cpu->sreg, SREG_N, N);
    set_bit(&cpu->sreg, SREG_Z, Z); set_bit(&cpu->sreg, SREG_S, S);
}
static void update_flags_logical(atmega128_t *cpu, uint8_t res) {
    set_bit(&cpu->sreg, SREG_V, 0);
    set_bit(&cpu->sreg, SREG_N, (res & 0x80) != 0);
    set_bit(&cpu->sreg, SREG_Z, res == 0);
    set_bit(&cpu->sreg, SREG_S, ((res & 0x80) != 0));
}

int avr_interp_exec(atmega128_t *cpu, const avr_insn_t *ins) {
    int cycles = 1;
    uint16_t next_pc = (uint16_t)(cpu->pc + ins->size);

    switch (ins->op) {
        case AVR_OP_NOP: break;
        case AVR_OP_LDI: cpu->regs[ins->rd] = (uint8_t)ins->k; break;
        case AVR_OP_MOV: cpu->regs[ins->rd] = cpu->regs[ins->rr]; break;
        case AVR_OP_ADD: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t r = (uint8_t)(a + b);
            cpu->regs[ins->rd] = r;
            update_flags_add(cpu, a, b, r);
            break;
        }
        case AVR_OP_ADC: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a + b + c);
            cpu->regs[ins->rd] = r;
            update_flags_add(cpu, a, b, r);
            break;
        }
        case AVR_OP_SUB: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t r = (uint8_t)(a - b);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, 0);
            break;
        }
        case AVR_OP_SUBI: {
            uint8_t a = cpu->regs[ins->rd]; uint8_t b = (uint8_t)ins->k;
            uint8_t r = (uint8_t)(a - b);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, 0);
            break;
        }
        case AVR_OP_SBC: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a - b - c);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, 1);
            break;
        }
        case AVR_OP_SBCI: {
            uint8_t a = cpu->regs[ins->rd]; uint8_t b = (uint8_t)ins->k;
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a - b - c);
            cpu->regs[ins->rd] = r;
            update_flags_sub(cpu, a, b, r, 1);
            break;
        }
        case AVR_OP_CP: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t r = (uint8_t)(a - b);
            update_flags_sub(cpu, a, b, r, 0);
            break;
        }
        case AVR_OP_CPC: {
            uint8_t a = cpu->regs[ins->rd], b = cpu->regs[ins->rr];
            uint8_t c = get_bit(cpu->sreg, SREG_C);
            uint8_t r = (uint8_t)(a - b - c);
            update_flags_sub(cpu, a, b, r, 1);
            break;
        }
        case AVR_OP_CPI: {
            uint8_t a = cpu->regs[ins->rd]; uint8_t b = (uint8_t)ins->k;
            uint8_t r = (uint8_t)(a - b);
            update_flags_sub(cpu, a, b, r, 0);
            break;
        }
        case AVR_OP_AND: case AVR_OP_ANDI: {
            uint8_t a = cpu->regs[ins->rd];
            uint8_t b = (ins->op == AVR_OP_AND) ? cpu->regs[ins->rr] : (uint8_t)ins->k;
            uint8_t r = a & b;
            cpu->regs[ins->rd] = r; update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_OR: case AVR_OP_ORI: {
            uint8_t a = cpu->regs[ins->rd];
            uint8_t b = (ins->op == AVR_OP_OR) ? cpu->regs[ins->rr] : (uint8_t)ins->k;
            uint8_t r = a | b;
            cpu->regs[ins->rd] = r; update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_EOR: {
            uint8_t r = cpu->regs[ins->rd] ^ cpu->regs[ins->rr];
            cpu->regs[ins->rd] = r; update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_COM: {
            uint8_t r = (uint8_t)~cpu->regs[ins->rd];
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_C, 1);
            update_flags_logical(cpu, r);
            break;
        }
        case AVR_OP_INC: {
            uint8_t r = (uint8_t)(cpu->regs[ins->rd] + 1);
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_V, r == 0x80);
            set_bit(&cpu->sreg, SREG_N, (r & 0x80) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_S, ((r & 0x80) != 0) ^ (r == 0x80));
            break;
        }
        case AVR_OP_DEC: {
            uint8_t r = (uint8_t)(cpu->regs[ins->rd] - 1);
            cpu->regs[ins->rd] = r;
            set_bit(&cpu->sreg, SREG_V, r == 0x7F);
            set_bit(&cpu->sreg, SREG_N, (r & 0x80) != 0);
            set_bit(&cpu->sreg, SREG_Z, r == 0);
            set_bit(&cpu->sreg, SREG_S, ((r & 0x80) != 0) ^ (r == 0x7F));
            break;
        }
        case AVR_OP_JMP:  next_pc = (uint16_t)ins->k;  cycles = 3; break;
        case AVR_OP_RJMP: next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; break;
        case AVR_OP_CALL: {
            uint16_t ret = (uint16_t)(cpu->pc + 2);
            atmega128_push(cpu, (uint8_t)(ret >> 8));
            atmega128_push(cpu, (uint8_t)(ret & 0xff));
            next_pc = (uint16_t)ins->k;
            cycles = 4;
            break;
        }
        case AVR_OP_RCALL: {
            uint16_t ret = (uint16_t)(cpu->pc + 1);
            atmega128_push(cpu, (uint8_t)(ret >> 8));
            atmega128_push(cpu, (uint8_t)(ret & 0xff));
            next_pc = (uint16_t)(cpu->pc + 1 + ins->disp);
            cycles = 3;
            break;
        }
        case AVR_OP_RET: case AVR_OP_RETI: {
            uint8_t lo = atmega128_pop(cpu);
            uint8_t hi = atmega128_pop(cpu);
            next_pc = (uint16_t)lo | ((uint16_t)hi << 8);
            if (ins->op == AVR_OP_RETI) set_bit(&cpu->sreg, SREG_I, 1);
            cycles = 4;
            break;
        }
        case AVR_OP_BRNE: if (!get_bit(cpu->sreg, SREG_Z)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BREQ: if ( get_bit(cpu->sreg, SREG_Z)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRCS: if ( get_bit(cpu->sreg, SREG_C)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRCC: if (!get_bit(cpu->sreg, SREG_C)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRMI: if ( get_bit(cpu->sreg, SREG_N)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRPL: if (!get_bit(cpu->sreg, SREG_N)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRLT: if ( get_bit(cpu->sreg, SREG_S)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_BRGE: if (!get_bit(cpu->sreg, SREG_S)) { next_pc = (uint16_t)(cpu->pc + 1 + ins->disp); cycles = 2; } break;
        case AVR_OP_IN:   cpu->regs[ins->rd] = atmega128_data_read(cpu, (uint16_t)(0x20 + ins->k)); break;
        case AVR_OP_OUT:  atmega128_data_write(cpu, (uint16_t)(0x20 + ins->k), cpu->regs[ins->rr]); break;
        case AVR_OP_PUSH: atmega128_push(cpu, cpu->regs[ins->rd]); cycles = 2; break;
        case AVR_OP_POP:  cpu->regs[ins->rd] = atmega128_pop(cpu); cycles = 2; break;
        case AVR_OP_LDS: {
            cpu->regs[ins->rd] = atmega128_data_read(cpu, ins->k);
            cycles = 2;
            break;
        }
        case AVR_OP_STS: {
            atmega128_data_write(cpu, ins->k, cpu->regs[ins->rr]);
            cycles = 2;
            break;
        }
        case AVR_OP_MOVW: {
            cpu->regs[ins->rd]     = cpu->regs[ins->rr];
            cpu->regs[ins->rd + 1] = cpu->regs[ins->rr + 1];
            break;
        }
        case AVR_OP_SEI: set_bit(&cpu->sreg, SREG_I, 1); break;
        case AVR_OP_CLI: set_bit(&cpu->sreg, SREG_I, 0); break;
        default:
            fprintf(stderr, "unimpl: %s (0x%04x) at pc=0x%04x\n",
                    avr_isa_mnemonic(ins->op), ins->raw, cpu->pc);
            break;
    }

    cpu->pc = next_pc;
    cpu->cycles += (uint64_t) cycles;
    return cycles;
}

int avr_interp_step(atmega128_t *cpu) {
    avr_insn_t ins;
    avr_isa_decode(cpu->flash, cpu->pc, &ins);
    return avr_interp_exec(cpu, &ins);
}
```

- [ ] **Step 2: Update `SRC_CORE` in the Makefile**

```make
SRC_CORE = alloc_track.c elf_loader.c avr_isa.c atmega128.c avr_interp.c
```

- [ ] **Step 3: Build and run the interpreter test**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: `test_avr_interp_main: OK`. If LDI test_avr_interp fails because
the opcode encoding in `test_avr_interp_main.c` was wrong, fix the
`put16` encoding in the test to match the actual `avr_isa_decode` output
(the test comments show the derivation).

- [ ] **Step 4: Commit**

```bash
cd benchmarks
git add c-avrora/avr_interp.h c-avrora/avr_interp.c c-avrora/test_avr_interp_main.c c-avrora/Makefile
git commit -m "feat(c-avrora): AVR interpreter core (common subset with SREG flags)"
```

---

### Task P1-09: Tracer — canonical trace line emitter

**Files:**
- Create: `benchmarks/c-avrora/tracer.h`
- Create: `benchmarks/c-avrora/tracer.c`
- Create: `benchmarks/c-avrora/test_tracer_main.c`

- [ ] **Step 1: Write `tracer.h`**

```c
#ifndef C_AVRORA_TRACER_H
#define C_AVRORA_TRACER_H

#include "atmega128.h"
#include "avr_isa.h"
#include <stdio.h>

typedef struct {
    FILE *out;
    unsigned max_instructions;
    unsigned emitted;
    int      header_written;
} tracer_t;

void tracer_init(tracer_t *t, FILE *out, unsigned max_instructions);
/* Emit one canonical line matching normalize_trace.py v1 format. */
void tracer_emit(tracer_t *t, const atmega128_t *cpu, const avr_insn_t *ins);
int  tracer_done(const tracer_t *t);

#endif
```

- [ ] **Step 2: Write `tracer.c`**

```c
#include "tracer.h"
#include <stdio.h>

void tracer_init(tracer_t *t, FILE *out, unsigned max_instructions) {
    t->out = out;
    t->max_instructions = max_instructions;
    t->emitted = 0;
    t->header_written = 0;
}

static void write_header(tracer_t *t) {
    fputs("# c-avrora tier-A trace v1\n", t->out);
    fputs("# fields: cycle pc mnemonic operands sreg regfile_fnv1a\n", t->out);
    t->header_written = 1;
}

void tracer_emit(tracer_t *t, const atmega128_t *cpu, const avr_insn_t *ins) {
    if (tracer_done(t)) return;
    if (!t->header_written) write_header(t);

    char ops[48];
    avr_isa_format_operands(ins, ops, sizeof ops);

    uint32_t rfh = atmega128_regfile_fnv1a(cpu);
    fprintf(t->out, "%llu 0x%04x %s %s 0x%02x 0x%08x\n",
            (unsigned long long) cpu->cycles,
            (unsigned) cpu->pc,
            avr_isa_mnemonic(ins->op),
            ops,
            (unsigned) cpu->sreg,
            (unsigned) rfh);
    t->emitted++;
}

int tracer_done(const tracer_t *t) {
    return t->emitted >= t->max_instructions;
}
```

- [ ] **Step 3: Write a small tracer unit test**

`benchmarks/c-avrora/test_tracer_main.c`:
```c
#include "tracer.h"
#include "avr_interp.h"
#include <stdio.h>
#include <string.h>

#define CHK(c, m) do { if (!(c)) { fprintf(stderr,"FAIL: %s\n", m); return 1; } } while(0)

int main(void) {
    uint8_t flash[64] = {0};
    flash[0] = 0x0A; flash[1] = 0xE2; /* ldi r16, 0x2A → 0xE20A */

    atmega128_t cpu;
    atmega128_init(&cpu, flash, sizeof flash, NULL);

    char buf[512] = {0};
    FILE *mf = fmemopen(buf, sizeof buf, "w");
    CHK(mf != NULL, "fmemopen");

    tracer_t t;
    tracer_init(&t, mf, 5);

    avr_insn_t ins;
    avr_isa_decode(cpu.flash, cpu.pc, &ins);
    tracer_emit(&t, &cpu, &ins);
    avr_interp_exec(&cpu, &ins);

    fflush(mf);
    fclose(mf);

    CHK(strstr(buf, "# c-avrora tier-A trace v1") != NULL, "trace header");
    CHK(strstr(buf, "ldi r16,0x2a") != NULL, buf);

    fprintf(stderr, "test_tracer_main: OK\n");
    return 0;
}
```

- [ ] **Step 4: Wire into Makefile**

```make
TESTS = test_elf_loader_main test_avr_isa_main test_avr_interp_main test_tracer_main
SRC_CORE = alloc_track.c elf_loader.c avr_isa.c atmega128.c avr_interp.c tracer.c

test_tracer_main: test_tracer_main.c tracer.o avr_interp.o avr_isa.o atmega128.o alloc_track.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
```

- [ ] **Step 5: Build and run**

```bash
cd benchmarks/c-avrora
make test-unit
```
Expected: all four tests pass.

- [ ] **Step 6: Commit**

```bash
cd benchmarks
git add c-avrora/tracer.h c-avrora/tracer.c c-avrora/test_tracer_main.c c-avrora/Makefile
git commit -m "feat(c-avrora): tier-A tracer emitting canonical format"
```

---

### Task P1-10: CLI driver — `avrora.c` single-mote entry point

**Files:**
- Create: `benchmarks/c-avrora/avrora.c`

- [ ] **Step 1: Write `avrora.c`**

`benchmarks/c-avrora/avrora.c`:
```c
/* avrora.c — Phase 1 CLI driver.
 *
 * Phase 1 scope: load ONE ELF, run a single simulated ATmega128, emit a
 * tier-A trace for the first N instructions, exit. No peripherals, no
 * radio, no threading. Future phases (2+) add multi-mote, peripherals,
 * and the real sensor-network loop.
 */

#include "elf_loader.h"
#include "atmega128.h"
#include "avr_interp.h"
#include "avr_isa.h"
#include "tracer.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s [options] <elf-file>\n"
        "\n"
        "Phase 1 options:\n"
        "  --trace=N         Emit tier-A trace for first N instructions (default 0)\n"
        "  --trace-out=PATH  Write trace to PATH (default: stdout)\n"
        "  --alloc-stats     Dump allocation counters on exit\n"
        "  --quiet           Suppress non-essential output\n"
        "\n"
        "Other DaCapo CLI args are accepted for forward-compatibility but\n"
        "ignored in Phase 1.\n", prog);
}

int main(int argc, char **argv) {
    unsigned trace_n = 0;
    const char *trace_out = NULL;
    int alloc_stats = 0;
    int quiet = 0;
    const char *elf_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--trace=", 8) == 0) {
            trace_n = (unsigned) strtoul(argv[i] + 8, NULL, 10);
        } else if (strncmp(argv[i], "--trace-out=", 12) == 0) {
            trace_out = argv[i] + 12;
        } else if (strcmp(argv[i], "--alloc-stats") == 0) {
            alloc_stats = 1;
        } else if (strcmp(argv[i], "--quiet") == 0) {
            quiet = 1;
        } else if (argv[i][0] != '-') {
            elf_path = argv[i];
        } else if (strncmp(argv[i], "-nodecount=", 11) == 0 ||
                   strncmp(argv[i], "-seconds=", 9) == 0 ||
                   strncmp(argv[i], "-platform=", 10) == 0 ||
                   strncmp(argv[i], "-simulation=", 12) == 0 ||
                   strncmp(argv[i], "-stagger-start=", 15) == 0) {
            /* Accepted for CLI-compat with DaCapo args; ignored in Phase 1. */
        } else {
            fprintf(stderr, "unknown arg: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }
    if (!elf_path) {
        usage(argv[0]);
        return 2;
    }

    track_allocs = alloc_stats;

    elf_image_t img;
    char err[256];
    if (elf_load(elf_path, &img, err, sizeof err) != 0) {
        fprintf(stderr, "elf_load failed: %s\n", err);
        return 1;
    }

    atmega128_t cpu;
    atmega128_init(&cpu, img.flash, img.flash_used, img.sram_init);

    FILE *tf = NULL;
    tracer_t tracer;
    if (trace_n > 0) {
        tf = trace_out ? fopen(trace_out, "w") : stdout;
        if (!tf) {
            fprintf(stderr, "cannot open trace output %s\n", trace_out ? trace_out : "stdout");
            elf_image_free(&img);
            return 1;
        }
        tracer_init(&tracer, tf, trace_n);
    }

    unsigned steps = 0;
    while (!(trace_n > 0 && tracer_done(&tracer))) {
        avr_insn_t ins;
        avr_isa_decode(cpu.flash, cpu.pc, &ins);
        if (trace_n > 0) tracer_emit(&tracer, &cpu, &ins);
        avr_interp_exec(&cpu, &ins);
        if (++steps > 10000000) break;   /* safety cap: 10M insn */
        if (trace_n == 0) break;         /* no trace requested = nothing to do in phase 1 */
    }

    if (tf && tf != stdout) fclose(tf);

    if (alloc_stats && !quiet) {
        fprintf(stderr, "alloc_count=%ld alloc_bytes=%ld free_count=%ld\n",
                alloc_count, alloc_bytes, free_count);
    }

    elf_image_free(&img);
    return 0;
}
```

- [ ] **Step 2: Add `avrora` binary target to Makefile**

Edit `benchmarks/c-avrora/Makefile`:
```make
SRC_CORE = alloc_track.c elf_loader.c avr_isa.c atmega128.c avr_interp.c tracer.c
OBJ_CORE = $(SRC_CORE:.c=.o)

all: avrora

avrora: avrora.c $(OBJ_CORE)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)
```
(Append the `all:` and `avrora:` rules; remove the old `all: $(OBJ_CORE)`.)

- [ ] **Step 3: Build and smoke-test**

```bash
cd benchmarks/c-avrora
make clean && make
./avrora --trace=20 ../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf
```
Expected: 20 canonical trace lines printed on stdout plus the header.
If the first trace line doesn't look like a plausible reset vector
instruction (usually `jmp <addr>` or `rjmp <disp>`), stop and debug
either the decoder (Task P1-05) or the ELF loader (Task P1-03).

- [ ] **Step 4: Commit**

```bash
cd benchmarks
git add c-avrora/avrora.c c-avrora/Makefile
git commit -m "feat(c-avrora): Phase 1 CLI driver — single-mote tracer entry point"
```

---

### Task P1-11: `make test-trace` for CntToRfm mote 0

**Files:**
- Modify: `benchmarks/c-avrora/Makefile`

- [ ] **Step 1: Add test-trace target**

Edit `benchmarks/c-avrora/Makefile` — replace the existing `test-trace:`
rule with:

```make
.PHONY: test-trace

TRACE_SIZE = 10000
CNT_ELF    = ../dacapo-23.11-MR2-chopin/dat/avrora/tinyos/CntToRfm.elf

test-trace: avrora
	@mkdir -p scratch
	./avrora --trace=$(TRACE_SIZE) --trace-out=scratch/trace_CntToRfm_mote0.raw $(CNT_ELF)
	python3 tools/normalize_trace.py --mote 0 --max-instructions $(TRACE_SIZE) \
	    < scratch/trace_CntToRfm_mote0.raw > scratch/trace_CntToRfm_mote0.txt
	diff -u golden/trace_CntToRfm_mote0.txt scratch/trace_CntToRfm_mote0.txt
	@echo "==> test-trace OK"
```

- [ ] **Step 2: Run it — expect either PASS or instructive diff**

```bash
cd benchmarks/c-avrora
make test-trace 2>&1 | head -50
```
Expected outcomes:

1. **PASS** — congratulations, the plan goal is met.
2. **Diff at line N** — each diff line identifies a divergence. Use it as
   the debugging signal: look up the PC, find the opcode in
   `avr_isa_mnemonic`, inspect the interpreter case. Common first-time
   divergences:
   - Wrong signed displacement in a branch (sign-extension bug).
   - Missing SREG flag update in SUBI/CPI (affects BRNE/BREQ targets).
   - Wrong SP initial value (0x10FF vs 0x1100-1).
   - I/O register access that changes the observable state (e.g. the
     firmware polls PIND before the tracer was ready).

   Fix the root cause, rerun. Do not proceed to Task P1-12 until the
   diff is empty.

- [ ] **Step 3: Commit when test-trace is green**

```bash
cd benchmarks
git add c-avrora/Makefile
git commit -m "feat(c-avrora): make test-trace passes for CntToRfm mote 0 first 10K instructions"
```

---

### Task P1-12: Update C_BENCHMARKS.md

**Files:**
- Modify: `benchmarks/C_BENCHMARKS.md`

- [ ] **Step 1: Add c-avrora row to the benchmark table**

Edit `benchmarks/C_BENCHMARKS.md`. Find the `## Benchmarks` table and
insert a new row before the `**Total**` row (preserve existing formatting):

```markdown
| **c-avrora** *(Phase 1)* | AVR sensor-network simulator | ELF32 AVR loader, ATmega128 ISA decoder + interpreter core (common subset), single-mote driver with tier-A instruction trace validation against Java avrora. | *see source* | 4 |
```

Then update the `**Total**` row to add the new line count and test count.
(Use `wc -l c-avrora/*.c c-avrora/*.h` to compute lines; each `test_*_main.c`
binary contributes "1 test" to the count convention used elsewhere.)

- [ ] **Step 2: Add a `### c-avrora (AVR Sensor-Network Simulator) — Phase 1` section**

Append after the `### c-fop` section a short detail block mirroring the
c-fop Phase 1 format:

```markdown
### c-avrora (AVR Sensor-Network Simulator) — Phase 1

Ports DaCapo's avrora benchmark — an instruction-level simulator for
ATmega128-based Mica2 sensor motes running TinyOS firmware. **Phase 1
status: interpreter core only** — loads an AVR ELF32 file, runs a single
simulated ATmega128, and emits a per-instruction trace that byte-matches
Java avrora (`avrora-cvs-20131011.jar`) for the first 10,000 instructions
of `CntToRfm.elf`.

- **Input** (Phase 1): `CntToRfm.elf` from `dat/avrora/tinyos/`
- **Pipeline**: ELF32 load → flash/SRAM image → ISA decode → interpreter → tier-A tracer
- **Validation**: `make test-trace` byte-compares the first 10K trace lines
  against `golden/trace_CntToRfm_mote0.txt`, which was generated by
  `tools/gen_goldens.sh` from the reference Java jar.
- **Phase 1 scope**: 4 unit test binaries. No peripherals, no radio,
  no threading. Commits all three golden tiers (trace/events/digest) for
  `small` and `default` presets in `golden/` so Phases 2–4 can compare
  against them as they land.

Phases 2–4 (separate plans) add peripherals, the CC1000 radio, cyclic
barriers, multi-mote execution, and full three-tier validation for both
DaCapo sizes. See `docs/superpowers/specs/2026-04-07-c-avrora-design.md`
for the full design.
```

- [ ] **Step 2: Verify the markdown renders cleanly**

```bash
cd benchmarks
head -20 C_BENCHMARKS.md  # quick visual check
```

- [ ] **Step 3: Commit**

```bash
cd benchmarks
git add C_BENCHMARKS.md
git commit -m "docs(c-avrora): add Phase 1 row and detail section to C_BENCHMARKS.md"
```

---

## Self-Review

After implementing all tasks, verify the plan's end-state matches the intent:

- [ ] **Tier-A golden passes for `CntToRfm.elf` mote 0**: `cd benchmarks/c-avrora && make test-trace` exits 0.
- [ ] **All unit tests pass**: `make test-unit` exits 0.
- [ ] **All goldens committed**: `ls benchmarks/c-avrora/golden/` shows `trace_CntToRfm_mote0.txt`, `trace_CntToRfm_mote1.txt`, `trace_RfmToLeds_mote2.txt`, `events_small.txt`, `events_default.txt`, `digest_small.txt`, `digest_default.txt`.
- [ ] **Normalizer tests pass**: `python3 -m pytest benchmarks/c-avrora/tools/ -v` exits 0.
- [ ] **C_BENCHMARKS.md updated**: contains `c-avrora *(Phase 1)*` row.
- [ ] **Spec reference valid**: the spec at `docs/superpowers/specs/2026-04-07-c-avrora-design.md` (commit `f7f2017` on master) matches the Phase 1 scope we implemented.

---

## What this plan does NOT cover (deferred to later plans)

- Peripherals: timers, GPIO, SPI, USART, ADC, interrupts (Phase 2).
- CC1000 radio model (Phase 3).
- Cyclic barrier + pthread-per-mote threading (Phase 3).
- Multi-mote execution and the `sensor-network` simulation loop (Phase 3).
- Tier-B event stream validation for the C port (Phase 2–3).
- Tier-C end-state digest validation for the C port (Phase 3).
- Scaling to `default` size (9 motes) (Phase 4).
- `benchmark.sh` head-to-head comparison (Phase 4).
- Allocator variants (`avrora_mimalloc`, etc.) (Phase 4).

The goldens in `golden/` for events and digest, and for both `small` and
`default` presets, are committed **up-front** so later phases can compare
against them as soon as the C port reaches the matching functionality.
