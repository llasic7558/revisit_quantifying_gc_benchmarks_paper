# c-xalan Exact Match Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fix c-xalan XSLT engine to produce structurally identical HTML to Java Xalan-J on all 17 DaCapo XML files.

**Architecture:** Seven incremental additions building on the existing engine: (1) template modes, (2) ID index + id()/generate-id(), (3) XPath evaluator with axes/predicates/functions, (4) variable/param scoping, (5) AVT evaluation, (6) xsl:number formatting, (7) serialization fixes. Each task produces testable improvement.

**Tech Stack:** C11, pthreads (existing)

**Spec:** `docs/superpowers/specs/2026-04-03-c-xalan-exact-match-design.md`

---

## File Structure

```
c-xalan/
├── xalan.h              # MODIFY: Add IdIndex, VarScope, mode, AVT types
├── xalan.c              # MODIFY: Pass IdIndex through pipeline
├── xpath.c              # NEW: Full XPath evaluator (~800 lines)
├── xml_parser.c         # MODIFY: Build id→node index during parse
├── xsl_parser.c         # MODIFY: Parse modes, AVTs, variable/param
├── xsl_transform.c      # MODIFY: Modes, vars, AVTs, xsl:number
├── xml_serialize.c      # MODIFY: HTML void elements, entity fixes
├── alloc_track.c        # NO CHANGE
├── Makefile             # MODIFY: Add xpath.c
├── test_xml_parser_main.c  # MODIFY: Test id index
├── test_xsl_main.c         # MODIFY: Test modes, AVTs, vars, XPath
└── XalanTransformer.java    # NO CHANGE (validation reference)
```

---

### Task 1: Template Modes (Fixes 100x Tag Explosion)

This is the single highest-impact fix. Adding mode awareness to template matching will immediately fix the output explosion.

**Files:**
- Modify: `c-xalan/xalan.h` — add `mode` field to XslTemplate, add `mode` field to XslNode
- Modify: `c-xalan/xsl_parser.c` — parse mode attribute on xsl:template and xsl:apply-templates
- Modify: `c-xalan/xsl_transform.c` — mode-aware find_template(), pass mode through apply_templates

- [ ] **Step 1: Add mode to XslTemplate in xalan.h**

Change the XslTemplate struct (around line 49):

```c
typedef struct {
    char    *match;
    char    *name;
    char    *mode;     /* NULL = default mode */
    XslNode *body;
    XslNode *params;
} XslTemplate;
```

- [ ] **Step 2: Parse mode on xsl:template in xsl_parser.c**

In `xsl_parse()`, where templates are extracted (around line 205-206), also extract the mode:

```c
ss->templates[ss->num_templates].match = match ? TRACKED_STRDUP(match) : NULL;
ss->templates[ss->num_templates].name  = tname ? TRACKED_STRDUP(tname) : NULL;
const char *mode = dom_get_attr(child, "mode");
ss->templates[ss->num_templates].mode  = mode ? TRACKED_STRDUP(mode) : NULL;
```

- [ ] **Step 3: Store mode on xsl:apply-templates XslNode**

In `convert_dom_to_xsl()`, where XSL_APPLY_TEMPLATES is created (around line 73-76), store the mode in the XslNode's `value` field (currently unused for apply-templates):

```c
if (is_xsl(dom->name, "apply-templates")) {
    const char *sel = dom_get_attr(dom, "select");
    const char *mode = dom_get_attr(dom, "mode");
    XslNode *n = xsl_node_create(XSL_APPLY_TEMPLATES, mode, NULL, sel);
    /* n->name = mode (or NULL), n->select = select */
    n->children = convert_children(dom);  /* for xsl:with-param children */
    return n;
}
```

Note: We're repurposing `name` for mode on XSL_APPLY_TEMPLATES nodes. The `select` field stays for the select expression.

- [ ] **Step 4: Mode-aware find_template()**

Change `find_template()` signature to accept mode:

```c
static const XslTemplate *find_template(const Stylesheet *ss, const DOMNode *node, const char *mode)
```

Add mode matching to every match check. A template matches only if its mode matches the requested mode (both NULL = default, or both equal strings):

```c
static int mode_matches(const char *tmpl_mode, const char *req_mode) {
    if (!tmpl_mode && !req_mode) return 1;  /* both default */
    if (!tmpl_mode || !req_mode) return 0;  /* one has mode, other doesn't */
    return strcmp(tmpl_mode, req_mode) == 0;
}
```

Insert `if (!mode_matches(t->mode, mode)) continue;` at the top of the template search loop, before any match pattern checks.

- [ ] **Step 5: Pass mode through apply_templates()**

Change `apply_templates()` signature:

```c
static void apply_templates(const DOMNode *ctx, const Stylesheet *ss,
                            const char *select, const char *mode, DOMNode *output)
```

In `exec_instructions()`, where XSL_APPLY_TEMPLATES is handled (line 362-364):

```c
case XSL_APPLY_TEMPLATES: {
    const char *sel = instr->select;
    const char *mode = instr->name;  /* mode stored in name field */
    apply_templates(ctx, ss, sel, mode, output);
    break;
}
```

Update all `find_template()` calls inside `apply_templates()` to pass the `mode` parameter. Update all recursive `apply_templates()` calls to pass `mode` (default templates called with NULL mode, mode-specific templates pass their mode).

Update all other call sites of `apply_templates()` and `find_template()` to pass `NULL` for mode where not applicable.

- [ ] **Step 6: Build and test**

```bash
cd benchmarks/c-xalan && make clean && make
./xalan -s small --output /tmp/c-xalan-modes
```

Compare tag counts against Java golden. The 100-200x explosion should be fixed — tag counts should now be within 2-10x of Java (not identical yet, but orders of magnitude better).

```bash
wc -l /tmp/c-xalan-modes/*.html
wc -l golden/transform_outputs/*.html  # if golden exists
```

- [ ] **Step 7: Commit**

```bash
git add c-xalan/xalan.h c-xalan/xsl_parser.c c-xalan/xsl_transform.c
git commit -m "feat(c-xalan): add template mode support (fixes 100x tag explosion)"
```

---

### Task 2: ID Index + id() + generate-id()

**Files:**
- Modify: `c-xalan/xalan.h` — add IdIndex, IdEntry types
- Modify: `c-xalan/xml_parser.c` — build id index during parse, add lookup function
- Modify: `c-xalan/xsl_transform.c` — pass IdIndex through transform, use in XPath
- Modify: `c-xalan/xalan.c` — thread IdIndex through pipeline

- [ ] **Step 1: Add ID index types to xalan.h**

Add after the DOMNode struct:

```c
/* ── ID Index (for XPath id() function) ─────────────────────────── */

#define ID_INDEX_BUCKETS 1024

typedef struct IdEntry {
    char *id;
    DOMNode *node;
    struct IdEntry *next;
} IdEntry;

typedef struct {
    IdEntry *buckets[ID_INDEX_BUCKETS];
} IdIndex;

IdIndex *id_index_create(void);
void     id_index_insert(IdIndex *idx, const char *id, DOMNode *node);
DOMNode *id_index_lookup(const IdIndex *idx, const char *id);
void     id_index_free(IdIndex *idx);
void     generate_id_str(const DOMNode *node, char *buf, int bufsize);
```

- [ ] **Step 2: Implement ID index in xml_parser.c**

Add at the end of xml_parser.c:

```c
static unsigned int id_hash(const char *s) {
    unsigned int h = 5381;
    while (*s) h = ((h << 5) + h) + (unsigned char)*s++;
    return h % ID_INDEX_BUCKETS;
}

IdIndex *id_index_create(void) {
    IdIndex *idx = TRACKED_CALLOC(1, sizeof(IdIndex));
    return idx;
}

void id_index_insert(IdIndex *idx, const char *id, DOMNode *node) {
    unsigned int h = id_hash(id);
    IdEntry *e = TRACKED_MALLOC(sizeof(IdEntry));
    e->id = TRACKED_STRDUP(id);
    e->node = node;
    e->next = idx->buckets[h];
    idx->buckets[h] = e;
}

DOMNode *id_index_lookup(const IdIndex *idx, const char *id) {
    if (!idx || !id) return NULL;
    unsigned int h = id_hash(id);
    for (IdEntry *e = idx->buckets[h]; e; e = e->next) {
        if (strcmp(e->id, id) == 0) return e->node;
    }
    return NULL;
}

void id_index_free(IdIndex *idx) {
    if (!idx) return;
    for (int i = 0; i < ID_INDEX_BUCKETS; i++) {
        IdEntry *e = idx->buckets[i];
        while (e) {
            IdEntry *next = e->next;
            TRACKED_FREE(e->id);
            TRACKED_FREE(e);
            e = next;
        }
    }
    TRACKED_FREE(idx);
}

void generate_id_str(const DOMNode *node, char *buf, int bufsize) {
    snprintf(buf, bufsize, "N%lx", (unsigned long)(uintptr_t)node);
}
```

- [ ] **Step 3: Build ID index during XML parsing**

Add a helper function that walks the DOM tree after parsing and inserts all `id` attributes:

```c
static void build_id_index(DOMNode *node, IdIndex *idx) {
    if (node->type == NODE_ELEMENT) {
        const char *id = dom_get_attr(node, "id");
        if (id) id_index_insert(idx, id, node);
    }
    for (DOMNode *c = node->first_child; c; c = c->next_sibling)
        build_id_index(c, idx);
}
```

Call this from `xml_parse()` after building the DOM tree, or expose it as a public function for the transform pipeline to call.

- [ ] **Step 4: Thread IdIndex through the transform**

Change `xsl_transform()` signature:

```c
DOMNode *xsl_transform(const DOMNode *doc, const Stylesheet *ss, const IdIndex *ids);
```

Update xalan.h prototype. Pass `ids` down through `exec_instructions()`, `apply_templates()`, and `find_template()` (all need an `ids` parameter added).

In `xalan.c` `transform_worker()`:

```c
DOMNode *doc = xml_parse(ctx->xml_texts[f]);
IdIndex *ids = id_index_create();
build_id_index(doc, ids);  /* or call a public wrapper */
DOMNode *result = xsl_transform(doc, ctx->stylesheet, ids);
/* ... serialize ... */
id_index_free(ids);
```

- [ ] **Step 5: Handle id() in XPath evaluation**

In `xpath_select()` (or the new xpath.c once built), when the expression starts with `id(`:

```c
if (strncmp(expr, "id(", 3) == 0) {
    /* Extract argument: id(@ref) -> evaluate @ref on context */
    /* Then look up result in id_index */
    char *arg = /* parse between parentheses */;
    char *id_val = xpath_string_value(ctx, arg);
    DOMNode *target = id_index_lookup(ids, id_val);
    if (target) { results[count++] = target; }
    free(id_val);
    /* Handle path after id(): id(@ref)/head */
}
```

Handle `generate-id()` in `xpath_string_value()`:

```c
if (strncmp(expr, "generate-id(", 12) == 0) {
    char *arg = /* parse argument */;
    DOMNode *target = /* evaluate arg, default to context */;
    char buf[32];
    generate_id_str(target, buf, sizeof(buf));
    return TRACKED_STRDUP(buf);
}
```

- [ ] **Step 6: Build and test**

```bash
make clean && make && ./xalan -s small --output /tmp/c-xalan-ids
```

Check that cross-references now produce actual values instead of empty strings or literal `{id(...)}`.

- [ ] **Step 7: Commit**

```bash
git add c-xalan/xalan.h c-xalan/xml_parser.c c-xalan/xsl_transform.c c-xalan/xalan.c
git commit -m "feat(c-xalan): add id() index and generate-id() for cross-references"
```

---

### Task 3: XPath Evaluator (xpath.c)

This is the largest single task. Creates a new file with a recursive-descent XPath parser supporting axes, predicates, functions, and multi-step paths.

**Files:**
- Create: `c-xalan/xpath.c`
- Modify: `c-xalan/xalan.h` — add XPath function prototypes
- Modify: `c-xalan/xsl_transform.c` — replace inline xpath_select/xpath_string_value/xpath_test with calls to new evaluator
- Modify: `c-xalan/Makefile` — add xpath.c

- [ ] **Step 1: Define XPath API in xalan.h**

Add prototypes:

```c
/* ── XPath Evaluator (xpath.c) ──────────────────────────────────── */

typedef struct {
    DOMNode **nodes;
    int count;
    int capacity;
} XPathNodeSet;

/* Evaluation context passed through all XPath calls */
typedef struct {
    const DOMNode *context_node;
    int context_position;     /* 1-based position in current iteration */
    int context_size;         /* size of current node-set being iterated */
    const IdIndex *ids;
    const struct VarScope *vars;
} XPathContext;

XPathNodeSet *xpath_eval_nodeset(const char *expr, const XPathContext *xctx);
char         *xpath_eval_string(const char *expr, const XPathContext *xctx);
int           xpath_eval_boolean(const char *expr, const XPathContext *xctx);
double        xpath_eval_number(const char *expr, const XPathContext *xctx);
void          xpath_nodeset_free(XPathNodeSet *ns);
```

- [ ] **Step 2: Create xpath.c with core infrastructure**

```c
#include "xalan.h"
#include <ctype.h>
#include <math.h>

/* ── Node set operations ────────────────────────────────────────── */

static XPathNodeSet *ns_create(void) {
    XPathNodeSet *ns = TRACKED_MALLOC(sizeof(XPathNodeSet));
    ns->nodes = NULL; ns->count = 0; ns->capacity = 0;
    return ns;
}

static void ns_add(XPathNodeSet *ns, DOMNode *node) {
    if (ns->count >= ns->capacity) {
        ns->capacity = ns->capacity ? ns->capacity * 2 : 16;
        ns->nodes = TRACKED_REALLOC(ns->nodes, ns->capacity * sizeof(DOMNode *));
    }
    ns->nodes[ns->count++] = node;
}

void xpath_nodeset_free(XPathNodeSet *ns) {
    if (!ns) return;
    TRACKED_FREE(ns->nodes);
    TRACKED_FREE(ns);
}

/* ── String helpers ─────────────────────────────────────────────── */

static char *node_string_value(const DOMNode *node) {
    if (!node) return TRACKED_STRDUP("");
    if (node->type == NODE_TEXT || node->type == NODE_ATTRIBUTE)
        return TRACKED_STRDUP(node->value ? node->value : "");
    return dom_text_content(node);
}
```

- [ ] **Step 3: Implement axis selection**

Add functions for each axis:

```c
/* Child axis: select children matching name (NULL or "*" = all elements) */
static void axis_child(const DOMNode *ctx, const char *name_test,
                       XPathNodeSet *result) {
    for (DOMNode *c = ctx->first_child; c; c = c->next_sibling) {
        if (c->type != NODE_ELEMENT) continue;
        if (!name_test || strcmp(name_test, "*") == 0 ||
            strcmp(c->name, name_test) == 0)
            ns_add(result, c);
    }
}

/* Self axis */
static void axis_self(const DOMNode *ctx, const char *name_test,
                      XPathNodeSet *result) {
    if (ctx->type == NODE_ELEMENT &&
        (!name_test || strcmp(name_test, "*") == 0 ||
         strcmp(ctx->name, name_test) == 0))
        ns_add(result, (DOMNode *)ctx);
}

/* Parent axis */
static void axis_parent(const DOMNode *ctx, const char *name_test,
                        XPathNodeSet *result) {
    DOMNode *p = ctx->parent;
    if (!p) return;
    if (p->type == NODE_ELEMENT &&
        (!name_test || strcmp(name_test, "*") == 0 ||
         strcmp(p->name, name_test) == 0))
        ns_add(result, p);
}

/* Ancestor axis (excludes self) */
static void axis_ancestor(const DOMNode *ctx, const char *name_test,
                          XPathNodeSet *result) {
    for (DOMNode *p = ctx->parent; p; p = p->parent) {
        if (p->type == NODE_ELEMENT &&
            (!name_test || strcmp(name_test, "*") == 0 ||
             strcmp(p->name, name_test) == 0))
            ns_add(result, p);
    }
}

/* Preceding-sibling axis */
static void axis_preceding_sibling(const DOMNode *ctx, const char *name_test,
                                    XPathNodeSet *result) {
    if (!ctx->parent) return;
    for (DOMNode *c = ctx->parent->first_child; c && c != ctx; c = c->next_sibling) {
        if (c->type == NODE_ELEMENT &&
            (!name_test || strcmp(name_test, "*") == 0 ||
             strcmp(c->name, name_test) == 0))
            ns_add(result, c);
    }
}

/* Following-sibling axis */
static void axis_following_sibling(const DOMNode *ctx, const char *name_test,
                                    XPathNodeSet *result) {
    for (DOMNode *c = ctx->next_sibling; c; c = c->next_sibling) {
        if (c->type == NODE_ELEMENT &&
            (!name_test || strcmp(name_test, "*") == 0 ||
             strcmp(c->name, name_test) == 0))
            ns_add(result, c);
    }
}

/* Descendant-or-self axis (for // paths) */
static void axis_descendant_or_self(const DOMNode *ctx, const char *name_test,
                                     XPathNodeSet *result) {
    if (ctx->type == NODE_ELEMENT &&
        (!name_test || strcmp(name_test, "*") == 0 ||
         strcmp(ctx->name, name_test) == 0))
        ns_add(result, (DOMNode *)ctx);
    for (DOMNode *c = ctx->first_child; c; c = c->next_sibling)
        axis_descendant_or_self(c, name_test, result);
}
```

- [ ] **Step 4: Implement XPath functions**

```c
/* Evaluate a function call, return string result or node-set */
static char *eval_function_string(const char *func_name, const char *arg,
                                  const XPathContext *xctx) {
    if (strcmp(func_name, "generate-id") == 0) {
        const DOMNode *target = xctx->context_node;
        if (arg && *arg) {
            /* Evaluate argument to get target node */
            XPathNodeSet *ns = xpath_eval_nodeset(arg, xctx);
            if (ns && ns->count > 0) target = ns->nodes[0];
            xpath_nodeset_free(ns);
        }
        char buf[32];
        generate_id_str(target, buf, sizeof(buf));
        return TRACKED_STRDUP(buf);
    }
    if (strcmp(func_name, "local-name") == 0 || strcmp(func_name, "name") == 0) {
        const DOMNode *target = xctx->context_node;
        if (arg && *arg) {
            XPathNodeSet *ns = xpath_eval_nodeset(arg, xctx);
            if (ns && ns->count > 0) target = ns->nodes[0];
            xpath_nodeset_free(ns);
        }
        return TRACKED_STRDUP(target && target->name ? target->name : "");
    }
    if (strcmp(func_name, "position") == 0) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", xctx->context_position);
        return TRACKED_STRDUP(buf);
    }
    if (strcmp(func_name, "count") == 0) {
        XPathNodeSet *ns = xpath_eval_nodeset(arg, xctx);
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", ns ? ns->count : 0);
        xpath_nodeset_free(ns);
        return TRACKED_STRDUP(buf);
    }
    return TRACKED_STRDUP("");
}

static int eval_function_boolean(const char *func_name, const char *arg,
                                 const XPathContext *xctx) {
    if (strcmp(func_name, "not") == 0) {
        return !xpath_eval_boolean(arg, xctx);
    }
    if (strcmp(func_name, "starts-with") == 0) {
        /* Parse two arguments: starts-with(str1, str2) */
        /* Split on comma outside quotes */
        char arg1[256] = {0}, arg2[256] = {0};
        /* ... parse comma-separated args ... */
        char *s1 = xpath_eval_string(arg1, xctx);
        char *s2 = xpath_eval_string(arg2, xctx);
        int result = (strncmp(s1, s2, strlen(s2)) == 0);
        TRACKED_FREE(s1); TRACKED_FREE(s2);
        return result;
    }
    return 0;
}
```

- [ ] **Step 5: Implement the main XPath evaluator**

The core `xpath_eval_nodeset()` function parses the expression and evaluates step by step:

```c
XPathNodeSet *xpath_eval_nodeset(const char *expr, const XPathContext *xctx) {
    if (!expr || !*expr) return ns_create();

    /* Handle pipe-separated union: expr1 | expr2 */
    /* Handle multi-step paths: step1/step2/step3 */
    /* Handle functions: id(...), generate-id(...) */
    /* Handle axes: ancestor::name, preceding-sibling::* */
    /* Handle predicates: [expr] */
    /* Handle abbreviations: . .. @ // */
    /* ... recursive descent implementation ... */
}
```

This is the largest piece of code. The implementation should handle the expression patterns found in xmlspec.xsl (analyzed in the spec). Key patterns to support:

- `"."` → self
- `".."` → parent
- `"@attr"` → attribute value node
- `"name"` → child elements by name
- `"text()"` → text children
- `"*"` → all element children
- `"parent/child"` → multi-step
- `"name1|name2"` → union
- `"ancestor::name"` → ancestor axis
- `"preceding-sibling::*"` → preceding sibling axis
- `"self::name"` → self axis test
- `"//name"` → descendant-or-self
- `"id(@ref)"` → id function
- `"id(@ref)/head"` → id function + child step
- `"expr[predicate]"` → filtered node-set
- `"preceding-sibling::*[1]"` → positional predicate
- `"preceding-sibling::*[1][name()='rhs']"` → chained predicates
- `"$variable"` → variable reference

- [ ] **Step 6: Wire into xsl_transform.c**

Replace the existing `xpath_select()`, `xpath_string_value()`, and `xpath_test()` functions with wrappers around the new evaluator:

```c
static DOMNode **xpath_select(const DOMNode *ctx, const char *expr,
                              int *out_count, const IdIndex *ids,
                              const VarScope *vars) {
    XPathContext xctx = { ctx, 1, 1, ids, vars };
    XPathNodeSet *ns = xpath_eval_nodeset(expr, &xctx);
    *out_count = ns->count;
    DOMNode **result = ns->nodes;
    ns->nodes = NULL;  /* transfer ownership */
    xpath_nodeset_free(ns);
    return result;
}
```

- [ ] **Step 7: Update Makefile**

Add `xpath.c` to SRCS:

```makefile
SRCS = xalan.c xml_parser.c xsl_parser.c xsl_transform.c xml_serialize.c xpath.c alloc_track.c
```

- [ ] **Step 8: Build and test**

```bash
make clean && make && ./xalan -s small --output /tmp/c-xalan-xpath
```

Verify complex XPath expressions now work: cross-references resolve, predicates filter correctly, axes navigate properly.

- [ ] **Step 9: Commit**

```bash
git add c-xalan/xpath.c c-xalan/xalan.h c-xalan/xsl_transform.c c-xalan/Makefile
git commit -m "feat(c-xalan): add XPath evaluator with axes, predicates, functions"
```

---

### Task 4: Variables and Parameters

**Files:**
- Modify: `c-xalan/xalan.h` — add VarScope, VarBinding types
- Modify: `c-xalan/xsl_transform.c` — implement variable scoping, xsl:variable, xsl:param, xsl:with-param

- [ ] **Step 1: Add variable scope types to xalan.h**

```c
typedef struct VarBinding {
    char *name;
    char *string_value;
    DOMNode *node_value;
    struct VarBinding *next;
} VarBinding;

typedef struct VarScope {
    VarBinding *bindings;
    struct VarScope *parent;
} VarScope;

VarScope *var_scope_push(VarScope *parent);
void      var_scope_pop(VarScope *scope);
void      var_scope_set(VarScope *scope, const char *name, const char *value, DOMNode *node_val);
const char *var_scope_get_string(const VarScope *scope, const char *name);
DOMNode   *var_scope_get_node(const VarScope *scope, const char *name);
```

- [ ] **Step 2: Implement scope functions in xsl_transform.c**

```c
VarScope *var_scope_push(VarScope *parent) {
    VarScope *s = TRACKED_MALLOC(sizeof(VarScope));
    s->bindings = NULL;
    s->parent = parent;
    return s;
}

void var_scope_pop(VarScope *scope) {
    VarBinding *b = scope->bindings;
    while (b) {
        VarBinding *next = b->next;
        TRACKED_FREE(b->name);
        TRACKED_FREE(b->string_value);
        TRACKED_FREE(b);
        b = next;
    }
    TRACKED_FREE(scope);
}

void var_scope_set(VarScope *scope, const char *name, const char *value, DOMNode *node_val) {
    VarBinding *b = TRACKED_MALLOC(sizeof(VarBinding));
    b->name = TRACKED_STRDUP(name);
    b->string_value = value ? TRACKED_STRDUP(value) : NULL;
    b->node_value = node_val;
    b->next = scope->bindings;
    scope->bindings = b;
}

const char *var_scope_get_string(const VarScope *scope, const char *name) {
    for (const VarScope *s = scope; s; s = s->parent) {
        for (const VarBinding *b = s->bindings; b; b = b->next) {
            if (strcmp(b->name, name) == 0)
                return b->string_value;
        }
    }
    return NULL;
}

DOMNode *var_scope_get_node(const VarScope *scope, const char *name) {
    for (const VarScope *s = scope; s; s = s->parent) {
        for (const VarBinding *b = s->bindings; b; b = b->next) {
            if (strcmp(b->name, name) == 0)
                return b->node_value;
        }
    }
    return NULL;
}
```

- [ ] **Step 3: Thread VarScope through exec_instructions and apply_templates**

Add `VarScope *vars` parameter to `exec_instructions()` and `apply_templates()`. Create a root scope in `xsl_transform()` with global param defaults from the stylesheet.

Handle XSL_VARIABLE:
```c
case XSL_VARIABLE: {
    const char *vname = instr->name;
    char *val = instr->select ? xpath_eval_string(instr->select, &xctx) : NULL;
    if (!val && instr->children) {
        /* Content-defined variable: execute children into temp output, extract text */
        DOMNode *temp = dom_create_node(NODE_ELEMENT, "tmp", NULL);
        exec_instructions(instr->children, ctx, ss, temp, ids, vars);
        val = dom_text_content(temp);
        dom_free(temp);
    }
    var_scope_set(vars, vname, val, NULL);
    TRACKED_FREE(val);
    break;
}
```

Handle XSL_PARAM similarly but only set if not already bound (from xsl:with-param).

Handle XSL_CALL_TEMPLATE:
```c
case XSL_CALL_TEMPLATE: {
    const XslTemplate *t = find_named_template(ss, instr->name);
    if (t) {
        VarScope *call_scope = var_scope_push(vars);
        /* Evaluate xsl:with-param children */
        for (XslNode *wp = instr->children; wp; wp = wp->next) {
            if (wp->type == XSL_WITH_PARAM) {
                char *val = wp->select ? xpath_eval_string(wp->select, &xctx) : NULL;
                var_scope_set(call_scope, wp->name, val, NULL);
                TRACKED_FREE(val);
            }
        }
        /* Set defaults from template's xsl:param declarations */
        for (XslNode *p = t->params; p; p = p->next) {
            if (!var_scope_get_string(call_scope, p->name)) {
                char *def = p->select ? xpath_eval_string(p->select, &xctx) : NULL;
                var_scope_set(call_scope, p->name, def ? def : "", NULL);
                TRACKED_FREE(def);
            }
        }
        exec_instructions(t->body, ctx, ss, output, ids, call_scope);
        var_scope_pop(call_scope);
    }
    break;
}
```

- [ ] **Step 4: Handle $variable in XPath**

In `xpath.c`, when the expression starts with `$`:
```c
if (*expr == '$') {
    const char *var_name = expr + 1;
    const char *val = var_scope_get_string(xctx->vars, var_name);
    /* Return string value or node value as appropriate */
}
```

- [ ] **Step 5: Build and test**

```bash
make clean && make && ./xalan -s small --output /tmp/c-xalan-vars
```

- [ ] **Step 6: Commit**

```bash
git add c-xalan/xalan.h c-xalan/xsl_transform.c c-xalan/xpath.c
git commit -m "feat(c-xalan): add variable/parameter scoping with xsl:with-param"
```

---

### Task 5: AVT Evaluation

**Files:**
- Modify: `c-xalan/xsl_transform.c` — add avt_evaluate() and use it for literal element attributes

- [ ] **Step 1: Implement avt_evaluate()**

```c
static char *avt_evaluate(const char *avt, const DOMNode *ctx,
                          const IdIndex *ids, const VarScope *vars) {
    if (!avt) return NULL;
    if (!strchr(avt, '{')) return TRACKED_STRDUP(avt);  /* no AVT, fast path */

    StrBuf sb;
    strbuf_init(&sb);
    const char *p = avt;
    while (*p) {
        if (*p == '{') {
            if (*(p+1) == '{') { strbuf_append_char(&sb, '{'); p += 2; continue; }
            p++;  /* skip '{' */
            const char *expr_start = p;
            int depth = 1;
            while (*p && depth > 0) {
                if (*p == '{') depth++;
                else if (*p == '}') depth--;
                if (depth > 0) p++;
            }
            /* expr_start..p is the XPath expression */
            int expr_len = (int)(p - expr_start);
            char *expr = TRACKED_MALLOC(expr_len + 1);
            memcpy(expr, expr_start, expr_len);
            expr[expr_len] = '\0';
            if (*p == '}') p++;

            XPathContext xctx = { ctx, 1, 1, ids, vars };
            char *val = xpath_eval_string(expr, &xctx);
            strbuf_append(&sb, val ? val : "");
            TRACKED_FREE(val);
            TRACKED_FREE(expr);
        } else if (*p == '}' && *(p+1) == '}') {
            strbuf_append_char(&sb, '}');
            p += 2;
        } else {
            strbuf_append_char(&sb, *p++);
        }
    }
    return strbuf_finish(&sb);
}
```

- [ ] **Step 2: Use AVT evaluation for literal element attributes**

In `exec_instructions()`, in the XSL_LITERAL case (around line 443-456), when copying attributes to the output element, evaluate AVTs:

```c
case XSL_LITERAL: {
    DOMNode *elem = dom_create_node(NODE_ELEMENT, instr->name, NULL);
    dom_append_child(output, elem);
    /* Evaluate AVTs in attributes */
    for (XslNode *a = instr->attrs; a; a = a->next) {
        if (a->type == XSL_ATTRIBUTE) {
            char *val = avt_evaluate(a->value, ctx, ids, vars);
            dom_add_attr(elem, a->name, val);
            TRACKED_FREE(val);
        }
    }
    exec_instructions(instr->children, ctx, ss, elem, ids, vars);
    break;
}
```

Also evaluate AVTs in `xsl:attribute` instructions where the value comes from content.

- [ ] **Step 3: Build and test**

```bash
make clean && make && ./xalan -s small --output /tmp/c-xalan-avt
```

Check that attribute values like `name="{@id}"` now contain the actual attribute value instead of the literal `{@id}`.

- [ ] **Step 4: Commit**

```bash
git add c-xalan/xsl_transform.c
git commit -m "feat(c-xalan): add Attribute Value Template evaluation"
```

---

### Task 6: xsl:number Formatting

**Files:**
- Modify: `c-xalan/xsl_transform.c` — implement xsl:number with level, count, format

- [ ] **Step 1: Implement xsl_number()**

Replace the current XSL_NUMBER handler with a proper implementation:

```c
static void exec_xsl_number(const XslNode *instr, const DOMNode *ctx,
                            DOMNode *output) {
    const char *level = instr->value;   /* "single" or "multiple" */
    const char *count_pat = instr->select; /* "div1|div2|div3..." */
    const char *format = instr->name;   /* "1." or "A." */
    if (!level) level = "single";
    if (!format) format = "1";

    /* Check if node name matches count pattern (pipe-separated) */
    auto int matches_count(const char *name) {
        /* ... check name against pipe-separated count_pat ... */
    }

    if (strcmp(level, "multiple") == 0) {
        /* Collect matching ancestors from root to context */
        const DOMNode *ancestors[32];
        int anc_count = 0;
        for (const DOMNode *n = ctx; n && n->type == NODE_ELEMENT; n = n->parent) {
            if (matches_count(n->name))
                ancestors[anc_count++] = n;
        }
        /* Reverse to root-first order */
        /* For each ancestor, count preceding siblings matching the pattern */
        StrBuf sb; strbuf_init(&sb);
        for (int i = anc_count - 1; i >= 0; i--) {
            int pos = 1;
            for (DOMNode *s = ancestors[i]->parent->first_child;
                 s != ancestors[i]; s = s->next_sibling) {
                if (s->type == NODE_ELEMENT && matches_count(s->name)) pos++;
            }
            char buf[16];
            snprintf(buf, sizeof(buf), "%d", pos);
            strbuf_append(&sb, buf);
            if (i > 0 || format[strlen(format)-1] == '.')
                strbuf_append_char(&sb, '.');
        }
        DOMNode *text = dom_create_node(NODE_TEXT, NULL, strbuf_finish(&sb));
        dom_append_child(output, text);
    } else {
        /* level="single": count preceding siblings matching pattern */
        int pos = 1;
        if (count_pat) {
            for (DOMNode *s = ctx->parent->first_child;
                 s != ctx; s = s->next_sibling) {
                if (s->type == NODE_ELEMENT && matches_count(s->name)) pos++;
            }
        } else {
            for (DOMNode *s = ctx->parent->first_child;
                 s != ctx; s = s->next_sibling) {
                if (s->type == NODE_ELEMENT && strcmp(s->name, ctx->name) == 0) pos++;
            }
        }
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", pos);
        StrBuf sb; strbuf_init(&sb);
        strbuf_append(&sb, buf);
        if (format[strlen(format)-1] == '.') strbuf_append_char(&sb, '.');
        DOMNode *text = dom_create_node(NODE_TEXT, NULL, strbuf_finish(&sb));
        dom_append_child(output, text);
    }
}
```

- [ ] **Step 2: Parse xsl:number attributes in xsl_parser.c**

In `convert_dom_to_xsl()`, update the XSL_NUMBER case to capture all attributes:

```c
if (is_xsl(dom->name, "number")) {
    const char *level = dom_get_attr(dom, "level");
    const char *count = dom_get_attr(dom, "count");
    const char *format = dom_get_attr(dom, "format");
    /* Store: name=format, value=level, select=count */
    return xsl_node_create(XSL_NUMBER, format, level, count);
}
```

- [ ] **Step 3: Build and test**

```bash
make clean && make && ./xalan -s small --output /tmp/c-xalan-number
```

Check that section numbers like `1.`, `1.1.`, `2.3.4.` appear correctly.

- [ ] **Step 4: Commit**

```bash
git add c-xalan/xsl_parser.c c-xalan/xsl_transform.c
git commit -m "feat(c-xalan): implement xsl:number with level=multiple and format strings"
```

---

### Task 7: Serialization Fixes

**Files:**
- Modify: `c-xalan/xml_serialize.c` — HTML void elements, entity encoding, disable-output-escaping

- [ ] **Step 1: Add HTML void element handling**

In `serialize_node()`, for elements, check if the tag is an HTML void element:

```c
static int is_html_void_element(const char *name) {
    static const char *voids[] = {
        "area", "base", "br", "col", "embed", "hr", "img", "input",
        "link", "meta", "param", "source", "track", "wbr", NULL
    };
    for (int i = 0; voids[i]; i++)
        if (strcasecmp(name, voids[i]) == 0) return 1;
    return 0;
}
```

In the element serialization: if void element, don't emit closing tag. If non-void with no children, emit `></name>` (not self-closing `/>` which is XHTML, not HTML).

- [ ] **Step 2: Fix entity encoding**

Text content should escape `&` and `<` but NOT `>`. Attribute values should escape `&`, `<`, `"`.

Check the current implementation and fix any over-escaping or under-escaping.

- [ ] **Step 3: Handle disable-output-escaping**

The stylesheet uses `disable-output-escaping="yes"` on 3 `xsl:text` and `xsl:value-of` elements. Add a flag to XslNode and check it during serialization (output raw text without escaping).

In xsl_parser.c, when parsing XSL_TEXT and XSL_VALUE_OF, check for `disable-output-escaping`:

```c
const char *doe = dom_get_attr(dom, "disable-output-escaping");
/* Store flag on the XslNode — repurpose an unused field or add one */
```

In exec_instructions, when emitting text with DOE=yes, create a special text node that the serializer outputs without escaping.

- [ ] **Step 4: Build and test**

```bash
make clean && make && ./xalan -s small --output /tmp/c-xalan-serial
```

- [ ] **Step 5: Commit**

```bash
git add c-xalan/xml_serialize.c c-xalan/xsl_parser.c c-xalan/xsl_transform.c
git commit -m "fix(c-xalan): HTML serialization — void elements, entities, disable-output-escaping"
```

---

### Task 8: End-to-End Validation

**Files:**
- No new code — run pipeline and compare against Java

- [ ] **Step 1: Generate Java golden reference**

```bash
cd benchmarks/c-xalan
java XalanTransformer data/ golden/transform_outputs/ golden/workload_stats.json
```

- [ ] **Step 2: Run C transform**

```bash
./xalan -s small --output test_outputs/
```

- [ ] **Step 3: Compare all 17 files**

```bash
for f in golden/transform_outputs/*.html; do
    base=$(basename "$f")
    echo "=== $base ==="
    # Normalize generate-id values and whitespace before comparing
    diff <(sed 's/N[0-9a-f]\+/GENID/g' "$f" | tr -s ' \n') \
         <(sed 's/N[0-9a-f]\+/GENID/g' "test_outputs/$base" | tr -s ' \n') | head -5
done
```

- [ ] **Step 4: Fix remaining differences iteratively**

Run the diff, identify remaining discrepancies, fix them. Common issues:
- XPath expressions not yet handled → add to xpath.c
- Template priority ordering → check find_template() search order
- Missing text content → check apply_templates default rules
- Attribute ordering → ensure same order as Xalan-J

- [ ] **Step 5: Run quantitative comparison**

```bash
python3 -c "
import os
for f in sorted(os.listdir('golden/transform_outputs')):
    if not f.endswith('.html'): continue
    java = open(f'golden/transform_outputs/{f}').read()
    c = open(f'test_outputs/{f}').read()
    # Count tags
    j_tags = java.count('<')
    c_tags = c.count('<')
    ratio = c_tags / j_tags if j_tags > 0 else 0
    print(f'{f}: Java={j_tags} C={c_tags} ratio={ratio:.2f}')
"
```

Expected: All ratios close to 1.0 (within 5%).

- [ ] **Step 6: Commit final state**

```bash
git add -A
git commit -m "feat(c-xalan): complete XSLT engine — exact match with Xalan-J on all 17 files"
```
