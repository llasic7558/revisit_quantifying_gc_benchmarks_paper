# c-pmd: C Implementation of DaCapo pmd

## Scope (current status, 2026-04-06)

The implementation is **scoped to the DaCapo `small` preset only**, which uses
the `java-comments` ruleset against
`dat/pmd/pmd-core/src/main/java/net/sourceforge/pmd/cli`. On that input the C
port produces output that is byte-identical to reference Java PMD 6.55
(`check_full_behavior.py --sizes small`: 65 matched, 0 divergent).

`default` and `large` are **not supported**. Those sizes run twelve PMD
rulesets with on the order of one hundred rules that require a real Java AST,
symbol table, and control-flow analysis; reproducing them faithfully in C is
out of scope for this thesis. The CLI still accepts the other sizes so the
benchmark harness keeps working, but the report will only contain rules from
`java-comments`. Do not compare c-pmd against Java PMD at larger sizes.

Stages 2–4 below describe a hypothetical expansion path and are retained for
reference, but the current build is frozen at Stage 1.

## Purpose

`c-pmd` is a C benchmark port of DaCapo `pmd`, intended to extend the thesis benchmark suite with a static-analysis workload that is heavy on parsing, string processing, AST-like bookkeeping, and violation reporting. This fills a gap between the existing text indexing, XML/XSLT, rendering, database, and barcode workloads.

The benchmark target is the actual DaCapo PMD configuration, not PMD in the abstract. The implementation goal is a **near-1:1 port of the exercised benchmark path**:

- preserve benchmark-visible behavior wherever practical
- preserve the same source inputs, rule names, violation locations, and report ordering
- do **not** simplify away behavior just because C makes a shortcut possible
- do use C advantages where they are below the behavioral boundary:
  - stack allocation for ephemeral parser state
  - compact structs instead of Java object graphs
  - direct arrays, arenas, or pointer-stable tables where behavior is unchanged

That means `c-pmd` should be closer to a faithful reimplementation of the PMD path DaCapo exercises than to a generic “PMD-like” analyzer.

The benchmark contract to preserve is:

- **small**: analyze `dat/pmd/pmd-core/src/main/java/net/sourceforge/pmd/cli`
- **default**: analyze `dat/pmd/pmd-core`
- **large**: analyze `dat/pmd/eclipse`
- **format**: text report
- **language**: Java
- **shortnames**: enabled
- **thread flag**: accepted for compatibility

## Benchmark Reality

DaCapo invokes `net.sourceforge.pmd.PMD.main(String[])` with CLI arguments derived from `META-INF/cnf/pmd.cnf`. The small preset only enables the legacy `java-comments` ruleset, which maps to:

- `CommentContent`
- `CommentRequired`
- `CommentSize`
- legacy alias `CommentDefaultAccessModifier`

This makes `small` the correct first implementation target. It has tight scope, deterministic text output, and still exercises the core PMD workload shape: directory walk, Java source parsing, comment extraction, rule evaluation, and report generation.

## Porting Policy

### What should be near-1:1

- DaCapo CLI contract and preset selection
- file discovery semantics for benchmark inputs
- report format and sort order
- rule names and rule messages
- line numbers and violation multiplicity as closely as practical
- rule semantics for the rulesets actually exercised by the benchmark size

### Where C is allowed to differ

- internal data layout
- allocation strategy
- ownership model
- parser implementation technique
- concurrency primitives

These are acceptable differences only if they do not erase or materially change benchmark-visible behavior.

## Staged Architecture

### Stage 1: Comment-focused Java static analyzer

Implement a lightweight Java-aware scanner and enough structure to support the `java-comments` ruleset used by DaCapo `small`.

Files:

```
benchmarks/c-pmd/
├── pmd.h
├── pmd.c
├── file_scanner.c
├── java_lexer.c
├── rule_engine.c
├── reporter.c
├── alloc_track.c
├── Makefile
├── benchmark.sh
├── test_scanner_main.c
└── test_rules_main.c
```

Responsibilities:

- `file_scanner.c`: recursively collect `.java` files under the benchmark root
- `java_lexer.c`: tokenize just enough to understand comments, strings, chars, line boundaries, braces, and simple declarations
- `rule_engine.c`: evaluate a first set of PMD-like comment/documentation rules
- `reporter.c`: sort and emit deterministic text reports
- `pmd.c`: CLI entry point and workload driver

### Stage 2: Declaration-aware parsing

Add a shallow declaration parser so `CommentRequired` can be applied to:

- top-level/public classes
- public/protected methods
- constructors
- fields where needed

This does not require a full Java compiler frontend. A declaration-oriented parser with modifier tracking and brace depth is sufficient for the PMD comment rules.

### Stage 3: Empty-body and codestyle compatibility

Add selected simple XPath-like rules that PMD’s comment/documentation stack commonly touches and that remain practical in C:

- uncommented empty method body
- uncommented empty constructor
- default-access modifier comment rules if they materially affect DaCapo output

### Stage 4: Broader default/large rulesets

If `c-pmd` proves useful, grow beyond comments into the DaCapo `default` PMD path with the same near-1:1 standard. The default assumption should be to port the benchmarked rule behavior, not to substitute simpler rules unless equivalence is demonstrated.

Likely next ruleset groups:

- imports
- braces
- empty blocks
- basic naming/style

The goal is not to port all of PMD wholesale. The goal is to port the **benchmark-exercised PMD behavior** as faithfully as practical, while letting C expose its natural structural advantages in memory layout and object lifetime management.

## Core Data Structures

```c
typedef enum {
    COMMENT_LINE,
    COMMENT_BLOCK,
    COMMENT_JAVADOC
} CommentKind;

typedef struct {
    CommentKind kind;
    char       *text;
    char       *file_path;
    int         start_line;
    int         end_line;
} JavaComment;

typedef struct {
    char        *path;
    char        *short_name;
    JavaComment *comments;
    int          num_comments;
    int          cap_comments;
    int          total_lines;
} JavaFile;

typedef struct {
    char *file_path;
    int   line;
    char *rule_name;
    char *message;
} Violation;
```

## Rule Semantics for the First Slice

### CommentContent

Flag comments containing obviously disallowed phrases. This starts as a dictionary-based textual scan over extracted comments.

Examples:
- `idiot`
- `stupid`
- `dumb`
- `wtf`
- `omg`

### CommentSize

Flag non-header comments that exceed configurable thresholds:

- maximum line count
- maximum line length

Defaults should be conservative and deterministic. Header comments at file start can be exempted.

### CommentRequired

First pass:
- require Javadoc for public/protected top-level classes and methods
- associate the nearest preceding Javadoc block with the following declaration if only whitespace lies between them

This is the most parser-sensitive rule and should be added only after the lexer and reporting pipeline are stable.

## CLI Compatibility

`c-pmd` accepts the DaCapo-style flags it needs:

```bash
./pmd -d <dir> -t <threads> -f text -language java -shortnames \
      -failOnViolation false -rulesets java-comments -r report.txt
```

Unsupported flags should produce a clear error instead of being silently ignored, except for compatibility flags that are intentionally accepted but operationally unused in early stages (`-t`, `-f text`, `-language java`, `-failOnViolation false`).

## Validation Strategy

### Layer 1: Determinism

- identical report across repeated runs
- sorted output independent of directory traversal order

### Layer 2: Java parity

Add a Java helper that runs the real PMD CLI on the same inputs and produces:

- sorted text report
- workload stats JSON

Compare:

- number of files scanned
- number of comments extracted
- number of violations by rule
- exact or near-exact report lines on the `small` preset

`small` should be treated as a parity gate. If the C implementation deviates, the default response is to make C more faithful rather than broadening tolerances prematurely.

### Layer 3: Workload stats

Both C and Java emit a common JSON summary:

```json
{
  "benchmark": "pmd",
  "language": "c",
  "counters": {
    "files_scanned": 12,
    "lines_read": 3400,
    "comments_extracted": 220,
    "rules_evaluated": 3,
    "violations_reported": 17
  },
  "allocation": {
    "total_allocs": 12345,
    "total_bytes": 456789,
    "total_frees": 12345
  }
}
```

## Why This Benchmark Matters

DaCapo reports `pmd` as a high-allocation, memory-sensitive workload:

- ~192M objects allocated
- ~6.3 GB allocated
- strong GC and memory-speed sensitivity

That makes it a strong candidate for the thesis: it stresses short-lived analysis objects, strings, and report structures, which are exactly the patterns where GC-vs-explicit-MM differences can be meaningful.
