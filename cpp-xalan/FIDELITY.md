# cpp-xalan Fidelity Assessment

## Status: SMALL + DEFAULT VALIDATED

`cpp-xalan` is an idiomatic C++ port of the DaCapo `xalan` subset-XSLT
workload, targeting output/counter parity with the existing `c-xalan` port
(itself a hand-rolled subset engine, not a full libxslt/Xalan
re-implementation — see `c-xalan`'s own scope notes and `JAVA_ANALYSIS.md`
here). Both the `small` development gate and the `default` acceptance gate
pass: unit tests are green, output is byte-identical or normalization-equal
across engines, counters match c-xalan exactly at both sizes, and
`--alloc-stats` shows no leak over a 512-rep/17-file `default` run.

**Claim boundary:** this is workload-equivalence, not a clean isolation of
GC cost. Per the repo's top-level `CLAUDE.md`, `xalan` is one of the
benchmarks that is output-equivalent but allocation-divergent from the JVM
(unlike `luindex`, the cleanest GC-vs-malloc case). Porting the C subset
engine to idiomatic C++ does not change that classification — `cpp-xalan`
should be read alongside `c-xalan` as a workload/output fidelity result, not
as a per-object allocation-shape match to `XalanTransformer`.

## Reproduction commands

Build (use `-j2`, not unbounded `-j` — a heavy parallel build OOM'd the dev
machine):

```bash
cd benchmarks
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target cpp_xalan -j2
```

Unit tests (6 binaries, ctest):

```bash
ctest --test-dir build -R cpp_xalan --output-on-failure
```

Data setup (cpp-xalan reuses c-xalan's DocBook/xmlspec.xsl corpus; not
committed under `cpp-xalan/`):

```bash
mkdir -p cpp-xalan/data
cp c-xalan/data/*.xml c-xalan/data/*.xsl cpp-xalan/data/
```

Equivalence suite (Gate A vs c-xalan, Gate B vs Java, determinism, counter
parity — all at `-s small`):

```bash
python3 -m pytest cpp-xalan/test_cpp_xalan_equivalence.py -v
```

Default-size run (counters + alloc stats; also the shape used for the
`-s default` acceptance gate):

```bash
cd cpp-xalan
../build/cpp-xalan/cpp_xalan -s default --alloc-stats
```

## Results

| Gate | Result |
|---|---|
| Unit tests (ctest, macOS Release) | 6/6 pass: `cpp_xalan_dom_parser`, `cpp_xalan_serialize`, `cpp_xalan_xpath`, `cpp_xalan_stylesheet`, `cpp_xalan_transform`, `cpp_xalan_smoke`. Warning-clean under `-Wall -Wextra -Wpedantic -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual`. |
| Gate A — small vs c-xalan (byte-for-byte) | 15/17 files byte-identical; 2/17 (`structure.html`, `template.html`) differ only in `generate-id()` label values (e.g. `name="N2b"` vs `name="N25"`), confirmed via a genid-only re-comparison. See caveats. |
| Gate B — small vs Java `XalanTransformer` | 17/17 match after `normalize_html` (root `conftest.py`) + generate-id stripping — the same normalization c-xalan's own suite uses against Java. |
| Determinism | Two `-s small` runs produce byte-identical output. |
| Counter parity vs c-xalan, small | Exact: transforms=34, nodes_visited=14482, templates_matched=5960, output_chars=483112. |
| Default run completion | `-s default` (512 reps × 17 files) completes rc=0 in ~7.9s (c-xalan reference: ~8.5s). |
| Counter parity vs c-xalan, default | Exact match vs `c-xalan --workload-stats`: transforms_executed=8704, xml_nodes_visited=3707392, templates_matched=1525760, output_chars_written=123676672. |
| Allocation (T1 operator-new interposer), default | alloc_count=13804328, free_count=13804328 (equal → no leak), alloc_bytes=2593477616 (~2.59 GB total). |
| T1↔T3 (`mallinfo2`) agreement | Unavailable on macOS (`mallinfo` is Linux-only); skipped on this dev platform. T1 alone shows alloc_count==free_count, i.e. no leak, on this platform. Full T1↔T3 cross-check is deferred to a Linux perf run per repo convention. |

## Caveats

- **Claim boundary (repeated for emphasis):** this port demonstrates
  workload/output equivalence across c-xalan / cpp-xalan / Java, not
  allocation-shape or GC-cost equivalence. `xalan` remains classified as
  output-equivalent-but-allocation-divergent in
  `docs/allocation-fidelity.md`; this port does not upgrade that
  classification and must not be treated as a clean GC-vs-malloc isolation
  case.
- **`generate-id()` label offset, 2/17 files.** cpp-xalan's DOM
  (`Dom.hpp`/`Dom.cpp`) models attributes as a value-type `Attribute{name,
  value}` field on `Node`, so parsing an attribute does not consume the
  global monotonic `node_id` counter. c-xalan's DOM allocates a real node
  per attribute at parse time, consuming a counter slot — this shifts the
  ordinal assigned to later element/text nodes by however many attributes
  preceded them in document order. It is a pure label offset, not a
  structural or content difference, and `generate-id()` values are
  implementation-defined XSLT — they are stripped in every cross-engine
  comparison in this repo (the same treatment c-xalan itself gets when
  compared against Java).
- **Output filename convention differs.** cpp-xalan writes `<name>.html`;
  c-xalan writes `<name>.t0.html` (thread-0 suffix, since c-xalan supports
  `-t N` rep-splitting); Java writes `<name>.html`. Equivalence tests
  account for this when pairing files across engines.
- **Single-threaded.** `-t` is accepted for CLI compatibility but ignored —
  there is no pthread rep-split, unlike c-xalan's `-t N` path. cpp-xalan
  always behaves like c-xalan's `-t 1`.
- **No libxslt/`--engine` backend.** c-xalan can optionally dispatch through
  libxslt (`--engine` / `XALAN_ENGINE`); cpp-xalan only implements the
  hand-rolled subset engine path.
- **XPath gaps are intentionally bug-for-bug faithful to c-xalan**, not a
  cpp-only regression: `and`/`or` boolean operators, arithmetic
  (`+ - * div mod`), and `substring*()` functions are NOT implemented in
  either engine's XPath subset, despite `data/xmlspec.xsl` using some of
  these constructs in unreached branches. This was verified against
  `c-xalan/xpath.c` (`eval_expr_boolean` has no `and`/`or` handling) before
  porting — cpp-xalan intentionally reproduces the same subset rather than
  extending it, to keep the two engines comparable.
- **T1↔T3 mallinfo agreement is Linux-only** and unchecked on this macOS
  dev host; `mallinfo2` is not available on macOS. The T1 (operator-new
  interposer) counters alone already show `alloc_count == free_count` at
  `default`, i.e. no leak, but the independent T3 cross-check needs a Linux
  perf run per this repo's harness conventions.
- `large` size was not run for this validation pass (default-size gate is
  the acceptance minimum per the porting skill; small is the development
  gate).
- **Result-tree-fragment (RTF) bodies containing element markup are outside
  the faithful subset.** When an `xsl:variable` / `xsl:param` /
  `xsl:with-param` / `xsl:attribute` body contains a literal or computed
  element, c-xalan materializes the RTF as a temporary DOM subtree and takes
  its `dom_text_content()` (text descendants only, all tags dropped), whereas
  cpp-xalan's fused transform+serialize would embed the element markup. This
  divergence is **latent on the actual workload**: every RTF-producing body in
  `data/xmlspec.xsl` is `select`-only or resolves to `value-of`/`text` (no
  element markup), which is why small-size output is byte-identical to
  c-xalan. It is documented here rather than fixed because the port targets
  workload-equivalence on this stylesheet, not a general-purpose XSLT engine;
  a stylesheet that puts element markup inside an RTF body is out of scope.
