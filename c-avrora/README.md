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
