# cpp-xalan: Java Workload Analysis

## 1. DaCapo Entry Point

The DaCapo xalan benchmark harness (`benchmarks/c-xalan/XalanTransformer.java`) uses
the standard Java XML transformation API:

```java
TransformerFactory factory = TransformerFactory.newInstance();
Source xslSource = new StreamSource(xslPath.toFile());
Transformer transformer = factory.newTransformer(xslSource);
```

This instantiates the **Apache Xalan-Java** XSLT processor, the reference JVM-side
implementation. The DaCapo suite specifies XSLT 1.0 semantics (via `xmlspec.xsl`),
and Xalan-Java implements this faithfully.

## 2. Upstream Library: Apache Xalan-Java (XSLT 1.0)

**Library:** `org.apache.xalan` (part of the JDK's default `TransformerFactory`
implementation on most Oracle/OpenJDK distributions).

**Specification:** XSLT 1.0 (W3C Recommendation).

**Stylesheet:** `xmlspec.xsl` — a **63 KB DocBook→HTML transformation** that
converts XML documents marked up in the DocBook 4.x schema to W3C-compliant HTML.
The stylesheet uses:
- Template-based matching (`<xsl:template match="...">`), including wildcard matchers
- `xsl:for-each` loops, `xsl:if` conditionals, `xsl:choose/when/otherwise`
- `xsl:value-of` to emit text nodes
- `xsl:attribute` to build element attributes
- `xsl:element` and literal element content
- XPath 1.0 expressions (predicates, axes, functions like `position()`, `count()`)
- String manipulation (`substring`, `concat`, `normalize-space`)
- Number formatting (`xsl:number`)
- Document structure traversal (ancestor, descendant, sibling axes)

## 3. Workload: Inputs, Corpus, and Sizes

### Corpus

**Data source:** DaCapo suite `dat/xalan/` directory (27 XML files from the DocBook
documentation corpus).

**Corpus selection:** All `.xml` files in the directory **except `index.xml`**
(which is a wrapper with entity includes and serves no distinct transformation role).

**Corpus ordering:** Files are **sorted lexicographically by filename** before
iteration. This matches Java's `Collections.sort(List<Path>)` behavior on string
paths and ensures deterministic, reproducible runs across platforms.

Example sorted filenames (14 files):
```
about_2.xml
attributes_2.xml
biblio_2.xml
...
version_2.xml
```

### Repetition Sizes

The benchmark runs the full corpus (N XML files) repeatedly:

| Size  | Repetitions | Total Transforms | Workload Scale  |
|-------|-------------|------------------|-----------------|
| small | 2           | 2 × 14 = 28      | ~1.5 MB HTML    |
| default | 512       | 512 × 14 = 7,168 | ~400 MB HTML    |
| large | 8192        | 8192 × 14 ≈ 115K | ~6.4 GB HTML    |

Each repetition processes the corpus in order (file 1, file 2, ..., file N), then
repeats. Reps are not parallelized in cpp-xalan (single-threaded only; see §8).

## 4. Transformation Pipeline: Visible Stages

The workload executes this sequence per XML file per repetition:

1. **XML Parsing** → DOM tree construction
   - Read raw XML text from file.
   - Incrementally parse into an in-memory DOM (Document Object Model) tree.
   - Build `Element`, `Attribute`, `Text`, `Comment`, `ProcessingInstruction` nodes.
   - Resolve namespace prefixes and build namespace scope chains.

2. **Stylesheet Parsing** (once, outside the rep loop)
   - Read and parse `xmlspec.xsl` into an XSLT abstract syntax tree (AST).
   - Build a **template table** indexed by (name, match pattern, priority) for efficient
     lookup during transformation.
   - Compile XPath expressions in predicates and select attributes.
   - Validate template structure and parameter/variable declarations.

3. **Template Matching & Execution** (per XML node during traversal)
   - Traverse the DOM in document order (depth-first, with specific tie-breaking per XSLT spec).
   - For each node, match against template patterns (using XPath predicates and wildcard patterns).
   - Execute the *best* matching template (highest priority, then document order).
   - During execution, emit output (text, elements, attributes) to a result buffer.
   - Handle recursive `xsl:apply-templates` to continue traversal.
   - Manage local variable scopes and parameter bindings.

4. **HTML Serialization** → text output
   - Traverse the result tree (also a DOM-like structure).
   - Emit well-formed HTML: opening/closing tags, attributes, text content.
   - Escape special characters (`<`, `>`, `&`, quotes) as needed.
   - Normalize whitespace per serialization rules.
   - Write to output file or return as string.

## 5. Visible Output

One `.html` file per input XML file, per iteration. On the final iteration only,
these are written to disk (benchmark outputs are not committed to git; see §9 below).

Example: `about_2.xml` → `about_2.html` (~15–50 KB HTML).

The HTML structure is determined by `xmlspec.xsl` and the input XML content.
Output files are **byte-deterministic** when run with the same input, stylesheet,
and XSLT engine (modulo any implementation-specific number formatting, attribute order,
or whitespace handling — see §7).

## 6. Hidden Workload Shape: Allocation Churn & Instruction Cache

### Per-Transform Allocation Churn

Each transform (one XML file, one stylesheet application):

1. **DOM tree** — proportional to input XML size (≈100 nodes per file for the DocBook
   corpus files). Allocated as node objects + attribute lists; freed after serialization.
2. **Temporary XPath node-sets** — during template matching, XPath expressions (e.g.,
   `<xsl:apply-templates select="section[1]"/>`) build transient node-set results.
   Allocated and freed within the matching/execution phase.
3. **Result tree DOM** — intermediate nodes built by output instructions
   (`xsl:element`, `xsl:attribute`, `xsl:text`); proportional to output HTML size.
4. **String buffers** — accumulation of output text (serialization buffer); grows
   dynamically as output is appended.

Total per-transform allocation: **50–300 KB** (varies by input/output size).
With 7,168 transforms in `default` size, total allocation throughput is significant
(100s of MB).

### Instruction Tree & Cache Locality

The XSLT instruction tree (result of parsing `xmlspec.xsl`) is **immutable** and
**reused across all transforms**. It is **not** copied or reallocated per-transform.
This means:
- **Instruction-cache friendliness**: the same template instructions are executed
  repeatedly, with high temporal locality.
- **Data-cache misses**: the instruction tree nodes stay hot; most cache misses occur
  during DOM traversal and XPath evaluation (data-dependent access patterns).

### String Building: Per-Node Output Emission

The serializer accumulates output incrementally:
```
for each result tree node:
    append node content to output buffer
```

Buffer growth follows a typical doubling pattern (reserve capacity → reallocate when
full), adding overhead proportional to `log(output_size)` reallocations. For a
≈50 KB output document, expect 3–5 reallocations.

## 7. Determinism Traps & Specification Compliance

### 7.1. Filename Sort Order

**Trap:** Filesystems return directory entries in undefined order. Transformations
must occur in a canonical order for determinism.

**Mitigation:** `XalanTransformer.java` explicitly calls `Collections.sort(xmlFiles)`
(line 54). This uses lexicographic string comparison on full file paths.

**cpp-xalan requirement:** Sort input filenames via `std::sort` on `std::string`
(or equivalent). Use **standard lexicographic string comparison**, not filesystem
order or locale-specific rules.

### 7.2. Unordered Map Iteration Order Must Not Leak

**Trap:** The stylesheet builds **indexed template tables** (`std::unordered_map`
keyed by template name, XPath expression hash, etc.). If the C++ port iterates over
these maps to produce output (e.g., emitting template debug info, or attribute emission
order), the unspecified iteration order will cause non-deterministic output.

**Mitigation:**
- Use `std::unordered_map` **only for lookup** (name → template), never for ordered
  emission.
- Use **`std::vector` with explicit sort order** for any output requiring deterministic
  order (e.g., wildcard template matching priority, attribute emission).
- Attribute emission order must match Java's serialization: typically, attributes are
  emitted in the order they appear in the source document or stylesheet (implementation-dependent).

### 7.3. Number Formatting & Rounding

**Trap:** XSLT `xsl:number` (decimal number formatting) uses **HALF-UP rounding**
(round 0.5 up). Java's `Math.round()` implements HALF-UP. C++'s `std::round()` and
integer truncation may differ.

**Mitigation:** When formatting numbers in `xsl:number` instructions:
- Implement HALF-UP rounding explicitly: `floor(x + 0.5)` for positive numbers.
- Match Java's precision and decimal-place handling exactly.

### 7.4. UTF-8 vs. UTF-16 / Unicode Edge Cases

**Trap:** Java's `String` is UTF-16 internally. `xmlspec.xsl` is encoded in UTF-8
(standard for XML). Character indices in XPath (e.g., `substring(s, 1, 5)`) count
UTF-16 code units in Java, not UTF-8 bytes.

**Mitigation:**
- Parse XML as **UTF-8** (matching Apache Xalan-Java's default encoding for .xml files).
- In XPath string functions (`substring`, `string-length`), count **Unicode code points**
  (or UTF-16 code units, which matches Java semantics for most BMP characters).
- The DocBook corpus (`xmlspec.xsl` and `*.xml` files) uses ASCII + basic Latin-1
  characters; no Emoji or exotic Unicode. This trap is **low risk** but must be
  accounted for in any non-ASCII test cases.

### 7.5. Attribute Emission Order in Serializer

**Trap:** When serializing an XML element to HTML, attributes must be emitted in a
canonical order, or the output will be non-deterministic.

**Mitigation:**
- **Collect attributes in order**: store them in a **`std::vector<Attribute>`**
  (preserving parse order) or **sort by name** (canonical order).
- The Java transformer typically emits attributes in **source document order**
  (how they appear in the original XML).

## 8. Threading Model

**Single-threaded only.**

The benchmark executes reps and file iterations serially:
```
for rep in 0..num_reps:
    for file in sorted(corpus):
        transform(file)
```

No thread-level parallelism. The CLI flag `-t` (thread count) is **accepted for
convention** but **ignored** — the port always runs with one thread.

**Rationale:** The Java reference (`XalanTransformer.java`) is single-threaded by design.
The upstream `c-xalan` includes multi-threaded rep-splitting, but that is **not** part
of the measurable workload for the paper (and complicates allocation tracking).

## 9. Workload Counters for Validation

Three **explicit counters** are incremented during transformation, for cross-language
equivalence checking:

| Counter | Unit | Incremented | Purpose |
|---------|------|-------------|---------|
| `xml_nodes_visited` | count | Once per XML DOM node during traversal | Validates parser/traversal equivalence |
| `templates_matched` | count | Once per template execution | Validates template matching/selection |
| `output_chars_written` | bytes | For each character written to output | Validates serialization output volume |

These counters are **not** just timing proxies — they validate that the transformation
pipeline visits the same nodes and executes the same number of templates as the reference.

**On `--alloc-stats`:** these counters plus allocation stats are written to JSON for
cross-language comparison (matching `cpp-luindex` / `cpp-sunflow` conventions).

## 10. Claim Boundary (Per Design Spec §1)

**CRITICAL:** This port preserves the *workload*, not JVM object layout / JIT /
runtime services. It is **not** a clean isolation of GC cost.

Per the repo `CLAUDE.md`, **xalan is currently output-equivalent but allocation-divergent**
from the JVM. This port does not change that status:

- JVM Xalan allocates through Java's GC (generational, mark-sweep, or ZGC).
- Native xalan allocates through `operator new` (backed by malloc/jemalloc/mimalloc).
- The **workload shape is equivalent** (same number of allocations, similar sizes).
- The **allocation *behavior* differs** (GC promotion, write barriers, heap fragmentation
  patterns) — NOT reflected in this native port.

This is **not a paper-facing clean GC-vs-malloc case**. Any performance comparison
must carry the caveat that the port measures **native-library efficiency**, not
**the overhead of garbage collection itself**. This caveat is documented in
`FIDELITY.md` and must appear in any prose using this benchmark for claims about GC.

## 11. Data Files (Not Committed)

DaCapo `dat/xalan/` is copied to `cpp-xalan/data/` at build time (via a
`setup-data` Makefile target or CMake equivalent). The directory is `gitignored`
because:
- Licensing: DaCapo suite data may have restrictions.
- Size: 27 XML files + stylesheet ≈ 1–2 MB (large for a repo).
- Regenerability: Data is stable upstream; no need to track diffs.

Fixture setup is documented in a `setup-data` step.

## 12. Test Fixtures & Golden Files

Unit tests validate parser/serializer correctness on small fixtures (not committed).
Equivalence tests compare `cpp-xalan` HTML output against:
- **c-xalan subset goldens** (byte-identical or normalized-identical).
- **Java `XalanTransformer` goldens** (normalized HTML diff within a documented threshold).

Golden outputs are **not committed** (data is regenerated on demand).

---

**References:**
- `c-xalan/XalanTransformer.java` — Java reference harness.
- `c-xalan/xalan.c` — C reference implementation (size presets, CLI).
- Design spec: `/docs/superpowers/specs/2026-07-11-cpp-xalan-subset-engine-port-design.md`
