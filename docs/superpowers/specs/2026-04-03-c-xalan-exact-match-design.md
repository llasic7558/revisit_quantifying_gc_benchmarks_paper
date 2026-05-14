# c-xalan: Exact Match with Java Xalan-J Output

## Purpose

Fix the c-xalan XSLT engine to produce identical HTML output to Java Xalan-J 2.7.2 as used by DaCapo Chopin. The current implementation has critical gaps causing 100-200x tag explosion and 7-93% text overlap failures.

## Current Bugs

1. **No template modes**: 7 modes (toc, divnum, number, number-simple, text, ref, notes) with 24 mode-specific templates — all ignored. Default-mode templates fire instead, causing geometric output explosion.
2. **No `id()` function**: 33 uses in xmlspec.xsl for cross-referencing. Produces empty results or literal `{id(@def)/@term}` strings in output.
3. **No `generate-id()`**: 9 uses for anchor names. Produces empty strings.
4. **No AVTs**: 21 attribute value templates like `name="{@id}"` stored as literal text instead of evaluated.
5. **No variables/params**: 6 global params, 3 local vars, 16 with-param calls — all declared but not executed.
6. **Primitive XPath**: Only child axis, `@attr`, `..`, `text()`, `*`, single `/`. Missing: preceding-sibling, ancestor, self, `//`, predicates, functions (local-name, name, position, count, not, starts-with).
7. **Incomplete `xsl:number`**: Missing `level="multiple"`, `count=` pattern, `format=` string.

## Architecture

```
xml_parser.c          Build DOM + id-to-node hash index
       |
       v
xsl_parser.c          Parse XSL into instruction tree
       |                 + mode on templates
       |                 + AVT detection on attributes
       |                 + variable/param declarations
       v
xsl_transform.c       Execute templates
       |                 + mode-aware find_template()
       |                 + variable/param scoping (VarScope chain)
       |                 + AVT evaluation on output attributes
       |                 + xsl:number formatting
       |
       +--- xpath.c   NEW: Full XPath evaluator
       |                 recursive-descent parser
       |                 axes: child, parent, ancestor, self,
       |                   preceding-sibling, following-sibling,
       |                   descendant-or-self (//)
       |                 predicates: [position()>1], [@attr='val'],
       |                   [name()='x'], [not(...)]
       |                 functions: id(), generate-id(), local-name(),
       |                   name(), position(), count(), not(),
       |                   starts-with()
       |                 multi-step: id(@def)/head, ancestor::prod/lhs
       v
xml_serialize.c       DOM tree to HTML string
                        + fix entity encoding
                        + fix whitespace handling
```

## ID Index

Build a hash map during XML parsing. When we encounter `id="binding"` on any element, store `"binding" -> DOMNode*`.

```c
typedef struct IdEntry {
    char *id;
    DOMNode *node;
    struct IdEntry *next;  /* chaining */
} IdEntry;

typedef struct {
    IdEntry **buckets;
    int num_buckets;
} IdIndex;
```

Built in `dom_parse()`, stored on the document node or passed as context. `id(@ref)` evaluates `@ref` on context node, looks up the string in the hash map, returns the target node.

## generate-id()

Returns a unique string for any DOM node. Uses node pointer cast to integer:

```c
void generate_id(DOMNode *node, char *buf, int bufsize) {
    snprintf(buf, bufsize, "N%lx", (unsigned long)(uintptr_t)node);
}
```

Values will differ from Java (Xalan-J uses its own scheme) but are internally consistent within a transform. Validation compares structure, not opaque ID values.

## Template Modes

```c
typedef struct {
    char    *match;
    char    *name;
    char    *mode;     /* NULL = default mode */
    XslNode *body;
    XslNode *params;
} XslTemplate;
```

`find_template(stylesheet, node, mode)` only considers templates whose `mode` matches. `xsl:apply-templates mode="toc"` passes `"toc"` to find_template. No mode attribute means default mode (NULL).

7 modes in xmlspec.xsl: `toc`, `divnum`, `number`, `number-simple`, `text`, `ref`, `notes`.

## Attribute Value Templates

Attributes on literal result elements may contain `{xpath-expression}`. At runtime, scan for `{...}`, evaluate each expression, concatenate with literal parts.

```c
char *avt_evaluate(const char *avt_string, DOMNode *context,
                   VarScope *vars, IdIndex *ids);
```

`"prefix-{@id}-{$var}-suffix"` becomes `"prefix-" + context.@id + "-" + vars.$var + "-suffix"`.

Escaped `{{` produces literal `{`. 21 AVTs in xmlspec.xsl.

## Variables and Parameters

Linked-list scope chain:

```c
typedef struct VarBinding {
    char *name;
    char *string_value;
    DOMNode *node_value;   /* for node-set values like id(@ref) */
    struct VarBinding *next;
} VarBinding;

typedef struct VarScope {
    VarBinding *bindings;
    struct VarScope *parent;
} VarScope;
```

- **Global params**: Set in root scope before transform. 6 params with defaults from stylesheet.
- **`xsl:variable`**: Evaluate select or content, bind in current scope.
- **`xsl:call-template` + `xsl:with-param`**: Push new scope with param values. Called template's `xsl:param` provides defaults.
- **Lookup**: Walk scope chain from inner to outer. `$name` syntax in XPath expressions.

## XPath Evaluator (xpath.c)

Recursive-descent parser for XPath 1.0 subset. Returns a node-set (array of DOMNode*) or a string value.

### Axes

| Axis | Syntax | Implementation |
|------|--------|----------------|
| child | `name` or `child::name` | Iterate first_child/next_sibling |
| parent | `..` | node->parent |
| self | `.` or `self::name` | Current node |
| attribute | `@name` | Search node->attrs list |
| ancestor | `ancestor::name` | Walk parent chain |
| preceding-sibling | `preceding-sibling::*` | Walk parent's children before this node |
| following-sibling | `following-sibling::*` | Walk next_sibling chain |
| descendant-or-self | `//name` | Recursive descent into subtree |

### Functions

| Function | Signature | Implementation |
|----------|-----------|----------------|
| `id(string)` | `id(@ref)` | Evaluate arg, look up in IdIndex |
| `generate-id(node?)` | `generate-id(.)` | Format node pointer as hex string |
| `local-name(node?)` | `local-name()` | Return node->name |
| `name(node?)` | `name()` | Return node->name (no namespaces) |
| `position()` | `position()` | Current 1-based position in iteration |
| `count(nodeset)` | `count(prod)` | Count nodes matching expression |
| `not(bool)` | `not(@diff)` | Negate boolean |
| `starts-with(s1,s2)` | `starts-with(@role,'x')` | strncmp |

### Predicates

Filter a node-set by evaluating an expression in each node's context:
- `[1]` — positional (keep first)
- `[@attr='value']` — attribute equality
- `[name()='rhs']` — function test
- `[not(@diff='add')]` — negated test
- `[position() > 1]` — positional comparison

### Multi-step paths

`id(@def)/head` → evaluate `id(@def)` to get a node, then select `head` children of that node.

`ancestor::prod/lhs` → find ancestor named `prod`, then select `lhs` children.

Each step narrows the node-set by applying the axis, node test, and predicates.

## xsl:number

16 uses in the stylesheet for section numbering. Key attributes:
- `level="single"` (default) or `level="multiple"`
- `count="div1|div2|div3|div4|div5"` — which ancestors to count
- `format="1."` — output format string

For `level="multiple"`, walk ancestor chain, count matching siblings at each level, format as `"1.2.3."`.

For `level="single"`, count preceding siblings matching the pattern, format as `"1."`.

## Serialization Fixes

- Fix entity encoding: `&`, `<`, `>`, `"` in attributes, `&`, `<` in text
- Whitespace: preserve text node whitespace, normalize attribute whitespace
- HTML void elements: `<br>`, `<hr>`, `<img>` without closing tags
- `disable-output-escaping`: 3 uses in stylesheet — output raw text without escaping

## File Changes

| File | Action | Description |
|------|--------|-------------|
| `xalan.h` | Modify | Add IdIndex, IdEntry, VarScope, VarBinding; add mode to XslTemplate; add AVT flag |
| `xpath.c` | New | Full XPath evaluator (~800 lines) |
| `xsl_parser.c` | Modify | Parse modes, AVTs, variable/param declarations |
| `xsl_transform.c` | Modify | Mode-aware matching, variable scoping, AVT eval, xsl:number |
| `xml_parser.c` | Modify | Build id→node index during parse |
| `xml_serialize.c` | Modify | Fix entity encoding, whitespace, void elements |
| `Makefile` | Modify | Add xpath.c |
| Tests | Modify | Update for new features |

## Validation

**Layer 1: Tag count parity** — C tag counts within 10% of Java (not 100-200x)

**Layer 2: Text content match** — >95% text overlap for all 17 XML files

**Layer 3: Structural HTML diff** — For each file, diff C vs Java HTML after normalizing whitespace and `generate-id()` values. Goal: zero structural differences.

**Success criteria**: All 17 XML files produce structurally identical HTML to Java Xalan-J, with differences limited to whitespace and `generate-id()` opaque values.
