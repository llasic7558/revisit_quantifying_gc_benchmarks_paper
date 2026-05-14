# Reference avrora jar

**Path:** `../../dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar`
**Source:** UCLA avrora, CVS tag `20131011` (matches `META-INF/cnf/avrora.cnf`).
**Version banner:** Beta 1.7.117, UCLA Compilers Group 2003-2007.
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

**Invocation form** (empirically verified 2026-04-07):

```
java -cp dacapo-23.11-MR2-chopin/jar/avrora/avrora-cvs-20131011.jar avrora.Main \
    -action=simulate \
    -platform=mica2 \
    -input=elf \
    -colors=false \
    -banner=false \
    -seconds=<N> \
    [-monitors=<list>] \
    [-simulation=sensor-network -nodecount=<A,B> -stagger-start=<cycles>] \
    <elf-files...>
```

Key flags:

- `-input=elf` — required; avrora defaults to `atmel` format
- `-colors=false` — strips ANSI escapes from stdout (we don't want them in goldens)
- `-banner=false` — suppresses the copyright banner (noise in goldens)

For side-by-side C-vs-Java reading during opcode porting, decompile the
relevant classes on demand with `cfr` or `javap -c` — the decompiled output
goes under `reference-java/extracted/` (git-ignored) so it can be regenerated.
