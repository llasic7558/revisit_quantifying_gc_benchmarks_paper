# CPU self-time split: main program vs external library

How much of each DaCapo Java benchmark executes in the benchmark's **own driver**
versus the **external library** it drives versus the **JDK** runtime. This
quantifies a load-bearing assumption of the paper: the native (C/C++) ports
reproduce the *library's* workload, because in the Java benchmarks there is
almost no application logic of the benchmark's own.

## Method

- Sample the DaCapo JVM with JDK Flight Recorder using the built-in `profile`
  settings (`jdk.ExecutionSample`, ~1 kHz, `stackdepth=256`).
- Attribute each self-sample to the **leaf frame's class** (the currently
  executing method), then bucket by package:
  - **main** — the benchmark's own driver, `org.dacapo.<name>.*`
  - **harness** — DaCapo scaffolding, `org.dacapo.harness.*` (timing, input-file
    MD5, setup). One-time measurement overhead, **excluded** from the workload split.
  - **jdk** — platform classes (`java.*`, `jdk.*`, `sun.*`, `com.sun.*`, `javax.*`)
  - **library** — everything else: the external framework/library being driven.
- Tooling: `perf_harness/cpu_profile.py` (capture), `perf_harness/cpu_table.py`
  (aggregate). Parser logic is unit-tested in
  `perf_harness/tests/test_cpu_parsers.py`.

**Why this is valid on macOS.** Unlike wall-clock/RSS (which need Linux
`perf`/`/proc` and are kept on Linux), the main-vs-library *ratio* is a property
of the workload and JIT, not the OS. These captures were taken on macOS
(Apple/Corretto builds); the split is OS-portable.

Run: `default` size, 3 iterations per JVM (1 for the heaviest server
benchmarks), one capture each.

## Results (`default` size)

| benchmark | samples | harness % | main % | library % | jdk % |
|---|--:|--:|--:|--:|--:|
| avrora | 989 | 0.1 | 0.1 | 85.6 | 14.3 |
| batik | 1098 | 0.8 | 0.0 | 43.8 | 56.2 |
| biojava | 3999 | 0.0 | 0.0 | 36.1 | 63.9 |
| cassandra ² | 2950 | 0.5 | 0.0 | 68.0 | 32.0 |
| eclipse | 8316 | 0.0 | 0.0 | 82.2 | 17.8 |
| fop | 831 | 0.0 | 0.1 | 64.1 | 35.7 |
| graphchi | 5326 | 7.7 | 0.0 | 94.8 | 5.2 |
| h2 | 24295 | 0.1 | 0.2 | 87.3 | 12.5 |
| h2o ² | 2713 | 0.0 | 0.0 | 91.0 | 9.0 |
| jme | 213 | 0.0 | 0.0 | 38.5 | 61.5 |
| jython | 3589 | 0.1 | 0.0 | 74.1 | 25.9 |
| kafka | 1856 | 1.9 | 0.0 | 46.1 | 53.9 |
| luindex | 4090 | 34.2 ¹ | 0.3 | 74.4 | 25.3 |
| lusearch | 15881 | 0.7 | 0.6 | 69.1 | 30.4 |
| pmd | 4972 | 0.2 | 0.0 | 71.9 | 28.1 |
| spring | 9705 | 0.1 | 0.1 | 46.1 | 53.8 |
| sunflow | 20424 | 0.0 | 0.0 | 99.5 | 0.5 |
| tomcat | 5901 | 0.5 | 0.9 | 37.6 | 61.5 |
| tradebeans ² | 466 | 0.4 | 0.0 | 50.6 | 49.4 |
| xalan | 1608 | 0.0 | 0.4 | 69.0 | 30.7 |
| zxing | 6038 | 0.0 | 0.0 | 66.9 | 33.1 |

Raw data: `perf_harness/results_cpu_split/cpu_split_default.csv` and the
per-benchmark `*_default_cpu.json` (which also carry `top_classes` for
spot-checking what the `library` bucket contains).

## Headline

**The benchmark's own driver (`main`) is ≤ 0.9 % of self-time for every one of
the 21 benchmarks — effectively zero.** The workload is entirely external
library (36–99.5 %, mean **66.5 %**) plus JDK runtime. This holds across the
whole DaCapo Chopin suite, not only the ported subset: these benchmarks are thin
drivers over large libraries. The informative axis is `library` vs `jdk` — e.g.
sunflow is 99.5 % its own rendering math, whereas biojava is 64 % JDK
(regex/strings) over a thinner library layer.

## Principal library per benchmark

| benchmark | external library (workload) |
|---|---|
| avrora | Avrora AVR simulator (`avrora.*`, `cck.*`) |
| batik | Apache Batik SVG (`org.apache.batik.*`) |
| biojava | BioJava (`org.biojava.*`) |
| cassandra | Apache Cassandra + YCSB (`org.apache.cassandra.*`) |
| eclipse | Eclipse JDT compiler (`org.eclipse.jdt.*`) |
| fop | Apache FOP / Batik / XML Graphics |
| graphchi | GraphChi + Apache Commons Math (`edu.cmu.graphchi.*`, `org.apache.commons.math.*`) |
| h2 | H2 database (`org.h2.*`), Derby OE driver |
| h2o | H2O ML (`hex.*`, `water.*`) |
| jme | jMonkeyEngine (`com.jme3.*`) |
| jython | Jython + ANTLR + ASM (`org.python.*`) |
| kafka | Apache Kafka (`org.apache.kafka.*`, `kafka.*`, `scala.*`) |
| luindex / lusearch | Apache Lucene (`org.apache.lucene.*`) |
| pmd | PMD (`net.sourceforge.pmd.*`) |
| spring | Spring + H2 (`org.springframework.*`, `org.h2.*`) |
| sunflow | Sunflow renderer (`org.sunflow.*`) |
| tomcat | Apache Tomcat + Eclipse JDT (JSP) |
| tradebeans | DayTrader on Wildfly + H2/Derby |
| xalan | Apache Xalan + Xerces (`org.apache.xalan.*`, `org.apache.xerces.*`) |
| zxing | ZXing (`com.google.zxing.*`) |

## Caveats

- **¹ luindex** — 34 % of *raw* samples are the harness MD5-hashing the corpus at
  setup (`Benchmark.getMD5`, proportional to input size, run once). It is
  excluded from the workload split; the tool warns when harness ≥ 25 %.
- **² older JDK required** (JVM version incompatibilities, not workload changes):
  - cassandra — JDK 21 + `-Djava.security.manager=allow`
  - tradebeans — JDK 21 (Wildfly 26 caps at Java ≤ 21)
  - h2o — JDK 16 (H2O supports Java 8–17)
  - All other benchmarks ran on JDK 25. The split is JDK-portable, so mixing JDK
    versions does not bias this statistic.
- **tradesoap** — not profiled (1 of 22). It starts Wildfly but fails during the
  SOAP round-trip even on JDK 21.
- **Low sample counts** (jme 213, tradebeans 466, fop 831) give noisier
  percentages — short runs even at `default` × iterations.

## Reproduce

```bash
cd benchmarks
# most benchmarks (JDK 25 on PATH / JAVA_HOME):
python3 -m perf_harness.cpu_profile --bench luindex --size default --iterations 3

# benchmarks needing an older JDK / extra flags:
JDK21=/Library/Java/JavaVirtualMachines/amazon-corretto-21.jdk/Contents/Home
python3 -m perf_harness.cpu_profile --bench cassandra --size default \
    --java-home "$JDK21" --jvm-arg=-Djava.security.manager=allow --dacapo-arg=-f --dacapo-arg=900

# aggregate everything captured at a size into the table above:
python3 -m perf_harness.cpu_table --size default \
    --out perf_harness/results_cpu_split/cpu_split_default
```
