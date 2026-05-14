# c-fop Phase 2 — Typed Property System (Phase 2-lite) — Design

**Status:** Design — awaiting implementation plan
**Author:** Brainstorming session, 2026-04-07
**Depends on:** Phase 1 (complete, branch `feat/c-fop`)
**Follows:** design doc `2026-04-06-c-fop-design.md` §5.2 (property set) with a scoped-down property list

## 1. Purpose and scope

Phase 1 of c-fop ships a **raw-string property storage skeleton**: `fo_properties.c` stores `(name, value)` string pairs, `fo_props_get_raw(name)` walks a parent chain to look up. That works for the placeholder layout (which ignores properties entirely) but is not enough for Phase 3's Knuth-Plass line breaker, which needs typed, resolved property values.

Phase 2 replaces the skeleton with a **real typed property system** scoped to exactly what Phase 3+ layout will read.

### Scope decision: Phase 2-lite (not the full 95-property system)

The initial brainstorming targeted ~95 properties covering the 54 DaCapo files comprehensively. After a scope check against the benchmark's actual purpose (explicit-MM baseline for the Hertz & Berger GC study), this was narrowed to **20 properties** — the ones Phase 3's block-and-inline layout will actually consume. The remaining properties (border, padding, table, list, writing-mode-relative, hyphenation, i18n) are accepted by the parser API but not stored; they are logged once and deferred to later phases when the layout code that reads them is built.

**Why 20 and not 95:** the benchmark's job is to exercise realistic allocation patterns, not to faithfully reproduce every XSL-FO feature. Parsing ~75 properties that no Phase 1–3 code reads would inflate the codebase without adding measurement value.

### Not-in-scope for Phase 2

- Shorthand expansion (`margin="10pt 5pt"`, `border="1pt solid"`). Only 2 corpus files use any shorthand (`missing-image.fo`, `rounded-corners.fo`) and both are deferred to Phase 5/6 anyway.
- Writing-mode-relative border synonyms (border-before/after/start/end). Phase 1 only does lr-tb writing mode.
- Border, padding (beyond the existence of the property id stub), table, list properties.
- The full 48-entry enum taxonomy. Phase 2-lite uses 8 enum constants (2 for font-weight: NORMAL, BOLD; 6 for text-align: LEFT, RIGHT, CENTER, JUSTIFY, START, END).
- Performance optimization of the property-set lookup (linear scan is fine at ~5 slots per node).

## 2. The 20 properties

| Prop | Name | Kind | Inherited | Initial | Notes |
|---|---|---|---|---|---|
| PROP_FONT_FAMILY | `font-family` | STRING | yes | `"Helvetica"` | First family name only; comma lists ignored |
| PROP_FONT_SIZE | `font-size` | LENGTH | yes | 12000 mpt (12pt) | Accepts em multiplier |
| PROP_FONT_WEIGHT | `font-weight` | ENUM | yes | ENUM_NORMAL | normal/bold/bolder/lighter/100–900 |
| PROP_LINE_HEIGHT | `line-height` | LENGTH | yes | 1.2em | Bare numbers = em |
| PROP_COLOR | `color` | COLOR | yes | `0x000000FF` (black) | |
| PROP_BACKGROUND_COLOR | `background-color` | COLOR | no | `0x00000000` (transparent) | |
| PROP_TEXT_ALIGN | `text-align` | ENUM | yes | ENUM_START | left/right/center/justify/start/end |
| PROP_START_INDENT | `start-indent` | LENGTH | yes | 0 | |
| PROP_END_INDENT | `end-indent` | LENGTH | yes | 0 | |
| PROP_SPACE_BEFORE | `space-before` | LENGTH | no | 0 | |
| PROP_SPACE_AFTER | `space-after` | LENGTH | no | 0 | |
| PROP_MARGIN_TOP | `margin-top` | LENGTH | no | 0 | |
| PROP_MARGIN_RIGHT | `margin-right` | LENGTH | no | 0 | |
| PROP_MARGIN_BOTTOM | `margin-bottom` | LENGTH | no | 0 | |
| PROP_MARGIN_LEFT | `margin-left` | LENGTH | no | 0 | |
| PROP_MASTER_NAME | `master-name` | STRING | no | `NULL` | |
| PROP_MASTER_REFERENCE | `master-reference` | STRING | no | `NULL` | |
| PROP_PAGE_HEIGHT | `page-height` | LENGTH | no | 11in (792000 mpt) | |
| PROP_PAGE_WIDTH | `page-width` | LENGTH | no | 8.5in (612000 mpt) | |
| PROP_FLOW_NAME | `flow-name` | STRING | no | `NULL` | |

Plus `PROP_UNKNOWN = 0` and `PROP__COUNT` sentinels. Total enum entries: 22.

## 3. Architecture and file layout

### Files touched

| File | Change | LOC delta |
|---|---|---|
| `c-fop/fo_properties.h` | Rewrite | +150 (was 25) |
| `c-fop/fo_properties.c` | Rewrite | +540 (was 43) |
| `c-fop/test_properties_main.c` | **New** | +200 |
| `c-fop/fo_tree.c` | 3 lines added (set parent pointer) | +3 |
| `c-fop/test_fo_tree_main.c` | 1 line changed (typed getter) | ±1 |
| `c-fop/Makefile` | 2 lines added (new test binary rule) | +2 |

**Total: ~895 LOC** (rough estimate: 150 header + 540 implementation + 200 tests + 5 Makefile/fo_tree tweaks). Option A from the brainstorming: single-file rewrite, all logic in `fo_properties.c`.

### Organization within `fo_properties.c`

```
Section 1: Name → prop_id table (NAME_TABLE[])           ~30 LOC
Section 2: Enum constants (#defines)                      ~20 LOC
Section 3: Metadata table (PROP_META[])                   ~80 LOC
Section 4: Length parser (parse_length)                   ~80 LOC
Section 5: Color parser (parse_color)                     ~80 LOC
Section 6: Custom parsers (font-weight, text-align,       ~60 LOC
           line-height)
Section 7: Parse dispatch (parse_value_for_id)            ~30 LOC
Section 8: Storage operations (store_slot, prop_value_free) ~60 LOC
Section 9: Public API + typed getters                     ~80 LOC
Section 10: Conditional test exports                      ~20 LOC
```

Each section has a visible `/* ========== N. Section Name ========== */` divider comment.

### Public API (in `fo_properties.h`)

```c
typedef enum {
    PROP_UNKNOWN = 0,
    PROP_FONT_FAMILY, PROP_FONT_SIZE, PROP_FONT_WEIGHT, PROP_LINE_HEIGHT,
    PROP_COLOR, PROP_BACKGROUND_COLOR,
    PROP_TEXT_ALIGN,
    PROP_START_INDENT, PROP_END_INDENT,
    PROP_SPACE_BEFORE, PROP_SPACE_AFTER,
    PROP_MARGIN_TOP, PROP_MARGIN_RIGHT, PROP_MARGIN_BOTTOM, PROP_MARGIN_LEFT,
    PROP_MASTER_NAME, PROP_MASTER_REFERENCE,
    PROP_PAGE_HEIGHT, PROP_PAGE_WIDTH,
    PROP_FLOW_NAME,
    PROP__COUNT
} prop_id_t;

typedef enum {
    PVAL_NONE = 0,
    PVAL_LENGTH,          /* resolved millipoints */
    PVAL_LENGTH_EM,       /* raw em × 1000, resolved lazily */
    PVAL_INT,
    PVAL_ENUM,
    PVAL_COLOR,           /* 0xRRGGBBAA */
    PVAL_STRING,          /* owned heap string */
    PVAL_PERCENT          /* raw percent × 1000 */
} prop_kind_t;

typedef struct prop_value {
    prop_kind_t kind;
    union {
        int32_t  length_mpt;
        int32_t  em_thousandths;
        int32_t  i;
        int32_t  enum_val;
        uint32_t rgba;
        char    *s;
        int32_t  percent_thousandths;
    } u;
} prop_value_t;

/* Enum value constants. Shared across properties; 0 reserved for unset. */
#define ENUM_NORMAL   1
#define ENUM_BOLD     4
#define ENUM_LEFT    10
#define ENUM_RIGHT   11
#define ENUM_CENTER  12
#define ENUM_JUSTIFY 13
#define ENUM_START   14
#define ENUM_END     15

typedef struct fo_property_set fo_property_set_t;

fo_property_set_t *fo_props_new(void);
void               fo_props_free(fo_property_set_t *p);
void               fo_props_set_parent(fo_property_set_t *p, fo_property_set_t *parent);

/* Attribute parser entry point. Internally parses `name` to a prop_id and
 * `value` to a typed prop_value, then stores. Unknown names are silently
 * ignored (with one-time log warning) so legacy FO files using unsupported
 * properties don't fail. */
void fo_props_set_from_attr(fo_property_set_t *p, const char *name, const char *value);

/* Typed getters — each does the inheritance walk. */
int32_t     fo_props_get_length_mpt(const fo_property_set_t *p, prop_id_t id);
int32_t     fo_props_get_int(const fo_property_set_t *p, prop_id_t id);
int32_t     fo_props_get_enum(const fo_property_set_t *p, prop_id_t id);
uint32_t    fo_props_get_color(const fo_property_set_t *p, prop_id_t id);
const char *fo_props_get_string(const fo_property_set_t *p, prop_id_t id);

/* Untyped for debug/dump */
prop_value_t fo_props_get_raw_value(const fo_property_set_t *p, prop_id_t id);

/* Name-to-id lookup (exposed for tests and error messages) */
prop_id_t fo_prop_id_from_name(const char *name);
```

### Dependencies

```
fo_properties.c ──► fop.h                         (TRACKED_*, STAGE_MALLOC)
fo_tree.c        ──► fo_properties.h              (only call is set_from_attr)
test_properties_main.c ──► fo_properties.h + fop.h
```

No new cross-module dependencies.

## 4. Data structures

### Storage

```c
typedef struct fo_property_set {
    struct { prop_id_t id; prop_value_t val; } *slots;
    size_t n_slots;
    size_t cap_slots;
    struct fo_property_set *parent;
} fo_property_set_t;
```

Sparse slots with linear search. Realloc-doubling growth starting at 4. Parent pointer enables the inheritance walk.

### Metadata table (`PROP_META[PROP__COUNT]`)

```c
typedef struct prop_meta {
    const char   *name;          /* canonical XSL-FO name */
    prop_kind_t   kind;           /* expected kind after parse */
    bool          inherited;      /* CSS/FO inheritance flag */
    prop_value_t  initial;        /* initial value */
    int         (*parse)(const char *value, prop_value_t *out);  /* optional override */
} prop_meta_t;

static const prop_meta_t PROP_META[PROP__COUNT] = {
    [PROP_UNKNOWN]         = { "",                  PVAL_NONE,   false,
                               { PVAL_NONE,   { .i = 0 } }, NULL },
    [PROP_FONT_FAMILY]     = { "font-family",       PVAL_STRING, true,
                               { PVAL_STRING, { .s = (char *)"Helvetica" } }, NULL },
    [PROP_FONT_SIZE]       = { "font-size",         PVAL_LENGTH, true,
                               { PVAL_LENGTH, { .length_mpt = 12000 } }, NULL },
    [PROP_FONT_WEIGHT]     = { "font-weight",       PVAL_ENUM,   true,
                               { PVAL_ENUM,   { .enum_val = ENUM_NORMAL } }, parse_font_weight },
    [PROP_LINE_HEIGHT]     = { "line-height",       PVAL_LENGTH, true,
                               { PVAL_LENGTH_EM, { .em_thousandths = 1200 } }, parse_line_height },
    [PROP_COLOR]           = { "color",             PVAL_COLOR,  true,
                               { PVAL_COLOR,  { .rgba = 0x000000FF } }, NULL },
    [PROP_BACKGROUND_COLOR]= { "background-color",  PVAL_COLOR,  false,
                               { PVAL_COLOR,  { .rgba = 0x00000000 } }, NULL },
    [PROP_TEXT_ALIGN]      = { "text-align",        PVAL_ENUM,   true,
                               { PVAL_ENUM,   { .enum_val = ENUM_START } }, parse_text_align },
    [PROP_START_INDENT]    = { "start-indent",      PVAL_LENGTH, true,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_END_INDENT]      = { "end-indent",        PVAL_LENGTH, true,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_SPACE_BEFORE]    = { "space-before",      PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_SPACE_AFTER]     = { "space-after",       PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_MARGIN_TOP]      = { "margin-top",        PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_MARGIN_RIGHT]    = { "margin-right",      PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_MARGIN_BOTTOM]   = { "margin-bottom",     PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_MARGIN_LEFT]     = { "margin-left",       PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 0 } }, NULL },
    [PROP_MASTER_NAME]     = { "master-name",       PVAL_STRING, false,
                               { PVAL_NONE,   { .s = NULL } }, NULL },
    [PROP_MASTER_REFERENCE]= { "master-reference",  PVAL_STRING, false,
                               { PVAL_NONE,   { .s = NULL } }, NULL },
    [PROP_PAGE_HEIGHT]     = { "page-height",       PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 792000 } }, NULL },  /* 11in */
    [PROP_PAGE_WIDTH]      = { "page-width",        PVAL_LENGTH, false,
                               { PVAL_LENGTH, { .length_mpt = 612000 } }, NULL },  /* 8.5in */
    [PROP_FLOW_NAME]       = { "flow-name",         PVAL_STRING, false,
                               { PVAL_NONE,   { .s = NULL } }, NULL },
};
```

## 5. Value parsing

### 5.1 Name → id lookup

Linear scan of `NAME_TABLE[]` (20 entries). Negligible cost.

```c
prop_id_t fo_prop_id_from_name(const char *name) {
    if (!name) return PROP_UNKNOWN;
    for (size_t i = 0; i < sizeof(NAME_TABLE)/sizeof(NAME_TABLE[0]); i++) {
        if (strcmp(NAME_TABLE[i].name, name) == 0) return NAME_TABLE[i].id;
    }
    return PROP_UNKNOWN;
}
```

### 5.2 Length parser

Handles eight units. Absolute units resolve immediately; `em` and `%` stored as relative markers.

```c
#define MPT_PER_POINT  1000
#define MPT_PER_PICA   12000
#define MPT_PER_INCH   72000
#define MPT_PER_CM     28346
#define MPT_PER_MM     2835
#define MPT_PER_PIXEL  750
```

Parser skips leading whitespace, calls `strtod`, skips whitespace before unit, dispatches on 2-char or 1-char unit suffix. Unknown unit → return -1. Bare number defaults to pt (FOP convention).

### 5.3 Color parser

```c
static const struct { const char *name; uint32_t rgba; } NAMED_COLORS[] = {
    { "black",       0x000000FF },
    { "white",       0xFFFFFFFF },
    { "red",         0xFF0000FF },
    { "green",       0x008000FF },
    { "blue",        0x0000FFFF },
    { "yellow",      0xFFFF00FF },
    { "gray",        0x808080FF },
    { "grey",        0x808080FF },
    { "silver",      0xC0C0C0FF },
    { "transparent", 0x00000000 },
};
```

Handles `#rgb`, `#rrggbb`, `rgb(r,g,b)`, and 10 named colors. Case-insensitive name matching.

### 5.4 Custom parsers

- **`parse_font_weight`**: accepts `normal` / `bold` / `bolder` / `lighter` / numeric 100–900. ≥600 → BOLD, else NORMAL. `bolder` → BOLD, `lighter` → NORMAL (simplified from CSS's context-sensitive semantics).
- **`parse_text_align`**: accepts `left` / `right` / `center` / `justify` / `start` / `end`.
- **`parse_line_height`**: bare number → em multiplier; otherwise delegates to `parse_length`.

### 5.5 Parse dispatch

```c
static int parse_value_for_id(prop_id_t id, const char *value, prop_value_t *out) {
    const prop_meta_t *meta = &PROP_META[id];
    if (meta->parse) return meta->parse(value, out);
    switch (meta->kind) {
        case PVAL_LENGTH:  return parse_length(value, out);
        case PVAL_COLOR:   return parse_color(value, out);
        case PVAL_STRING:
            out->kind = PVAL_STRING;
            out->u.s = TRACKED_STRDUP(value);
            return out->u.s ? 0 : -1;
        case PVAL_INT: {
            char *endp;
            long n = strtol(value, &endp, 10);
            if (endp == value || *endp != '\0') return -1;
            out->kind = PVAL_INT;
            out->u.i = (int32_t)n;
            return 0;
        }
        default:
            return -1;
    }
}
```

### 5.6 `fo_props_set_from_attr`

```c
void fo_props_set_from_attr(fo_property_set_t *p, const char *name, const char *value) {
    if (!p || !name || !value) return;
    prop_id_t id = fo_prop_id_from_name(name);
    if (id == PROP_UNKNOWN) {
        log_once_unknown_property(name);  /* dedupe via bitset */
        return;
    }
    prop_value_t v = {0};
    if (parse_value_for_id(id, value, &v) < 0) {
        log_parse_error(name, value);
        return;
    }
    store_slot(p, id, v);
}
```

## 6. Inheritance and typed getters

### Raw-value lookup with inheritance walk

```c
prop_value_t fo_props_get_raw_value(const fo_property_set_t *p, prop_id_t id) {
    if (id <= PROP_UNKNOWN || id >= PROP__COUNT) {
        prop_value_t none = { PVAL_NONE, { .i = 0 } };
        return none;
    }
    const prop_meta_t *meta = &PROP_META[id];
    for (const fo_property_set_t *cur = p; cur; cur = meta->inherited ? cur->parent : NULL) {
        for (size_t i = 0; i < cur->n_slots; i++) {
            if (cur->slots[i].id == id) return cur->slots[i].val;
        }
        if (!meta->inherited) break;
    }
    return meta->initial;
}
```

The `cur = meta->inherited ? cur->parent : NULL` step handles both the inherited and non-inherited cases in a single loop: non-inherited properties advance to NULL after checking `p` once, inherited properties walk the chain.

### `fo_props_get_length_mpt` (with em/percent resolution)

```c
int32_t fo_props_get_length_mpt(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    switch (v.kind) {
        case PVAL_LENGTH:
            return v.u.length_mpt;
        case PVAL_LENGTH_EM: {
            int32_t font_size_mpt = 12000;  /* default */
            if (id != PROP_FONT_SIZE) {
                font_size_mpt = fo_props_get_length_mpt(p, PROP_FONT_SIZE);
            }
            return (int32_t)((int64_t)v.u.em_thousandths * font_size_mpt / 1000);
        }
        case PVAL_PERCENT:
            /* Phase 2-lite: percentages resolve to 0 (no containing block). */
            return 0;
        case PVAL_INT:
            return v.u.i * MPT_PER_POINT;
        default:
            return 0;
    }
}
```

The `id != PROP_FONT_SIZE` guard prevents infinite recursion when resolving an em-valued font-size. In that case the default 12000 mpt is used, which is correct when no inherited font-size exists.

### Other typed getters

```c
int32_t fo_props_get_enum(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    return (v.kind == PVAL_ENUM) ? v.u.enum_val : 0;
}

uint32_t fo_props_get_color(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    return (v.kind == PVAL_COLOR) ? v.u.rgba : 0x000000FF;
}

const char *fo_props_get_string(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    return (v.kind == PVAL_STRING) ? v.u.s : NULL;
}

int32_t fo_props_get_int(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    return (v.kind == PVAL_INT) ? v.u.i : 0;
}
```

## 7. Storage lifecycle

### `store_slot` (takes ownership)

```c
static void store_slot(fo_property_set_t *p, prop_id_t id, prop_value_t v) {
    /* Replace existing slot if present */
    for (size_t i = 0; i < p->n_slots; i++) {
        if (p->slots[i].id == id) {
            prop_value_free(&p->slots[i].val);
            p->slots[i].val = v;
            return;
        }
    }
    /* Grow */
    if (p->n_slots == p->cap_slots) {
        size_t nc = p->cap_slots ? p->cap_slots * 2 : 4;
        void *ns = TRACKED_REALLOC(p->slots, nc * sizeof(*p->slots));
        if (!ns) { prop_value_free(&v); return; }
        p->slots = ns;
        p->cap_slots = nc;
    }
    p->slots[p->n_slots].id = id;
    p->slots[p->n_slots].val = v;
    p->n_slots++;
}
```

On grow failure, the incoming value is freed (to release any PVAL_STRING payload) before returning.

### `fo_props_free` (teardown)

```c
void fo_props_free(fo_property_set_t *p) {
    if (!p) return;
    for (size_t i = 0; i < p->n_slots; i++) {
        prop_value_free(&p->slots[i].val);
    }
    TRACKED_FREE(p->slots);
    TRACKED_FREE(p);
}
```

Does not recurse into `parent` — the parent property set is owned by the parent FO node, freed when `fo_node_free_recursive` walks the tree.

## 8. `fo_tree.c` changes

Exactly three lines added to the SAX handler. After appending a child, set its parent pointer:

```c
if (b->current) {
    fo_node_append_child(b->current, n);
    if (n->props && b->current->props) {
        fo_props_set_parent(n->props, b->current->props);
    }
}
```

The existing `fo_props_set_from_attr` call is unchanged. It now does real typed parsing internally.

## 9. Testing

`test_properties_main.c` ships ~40 assertions across 29 test functions in 5 groups:

- **Group A (13 tests):** value parsing — length in each unit, color in each form, font-weight, text-align, malformed inputs
- **Group B (1 test):** name → id lookup
- **Group C (5 tests):** set/get round-trip, slot replacement, unknown-attribute rejection
- **Group D (5 tests):** initial values for unset properties
- **Group E (6 tests):** inheritance walks, 3-level deep chains, child override, non-inherited properties don't inherit, em resolution against inherited font-size

### Static parser visibility

Group A's tests call `parse_length`, `parse_color`, `parse_font_weight`, `parse_text_align` directly. These are normally `static` in `fo_properties.c`. A conditional block at the bottom of the file re-exports them when `FO_PROPS_TEST_EXPORTS` is defined:

```c
#ifdef FO_PROPS_TEST_EXPORTS
int cfop_test_parse_length(const char *v, prop_value_t *o) { return parse_length(v, o); }
int cfop_test_parse_color(const char *v, prop_value_t *o)  { return parse_color(v, o); }
int cfop_test_parse_font_weight(const char *v, prop_value_t *o) { return parse_font_weight(v, o); }
int cfop_test_parse_text_align(const char *v, prop_value_t *o)  { return parse_text_align(v, o); }
#endif
```

The test main uses the `cfop_test_*` aliases. Production `fo_properties.o` is compiled without the flag, keeping the internals private.

### Makefile changes

```make
TESTS = test_xml_parser_main test_fo_tree_main test_properties_main \
        test_fonts_afm_main test_pdf_writer_main

test_properties_main: test_properties_main.c fo_properties.c alloc_track.o
	$(CC) $(CFLAGS) -DFO_PROPS_TEST_EXPORTS -o $@ $^ $(LDLIBS)
```

Note this rule compiles `fo_properties.c` (not `.o`) with the test-exports flag. The normal `fo_properties.o` build is unchanged.

### Golden file behavior

`make test-golden` should continue passing because Phase 1's placeholder layout ignores properties entirely. Phase 2 only changes what's stored in FO nodes; the final PDF bytes are unchanged until Phase 3 wires up real layout. If the golden check fails after Phase 2 lands, that indicates a bug worth investigating before merge.

## 10. Error handling

- **Unknown property name**: logged once per unique name via a bitset, call returns silently. No impact on fo_tree build.
- **Parse error** (malformed length, bad color, unknown enum value): logged with `(property, value)` context, call returns silently. Property stays unset → typed getter returns the initial value from metadata.
- **OOM in storage growth**: the incoming `prop_value_t` is freed to release any PVAL_STRING payload, then the function returns. The set is left consistent but missing the intended slot.
- **NULL arguments to public API**: silently no-op. Matches the defensive style of the rest of c-fop.

No `fop_status_t` return from `fo_props_set_from_attr` — the SAX handler can't usefully recover from a per-attribute parse failure, and failing the whole parse would be too aggressive for ill-formed but recoverable input.

## 11. Success criteria

Phase 2 is complete when:

1. **All existing tests still pass**: xml_parser 33/33, fo_tree 10/10, fonts_afm 11/11, pdf_writer 9/9, golden check OK.
2. **`test_properties_main` passes**: ~40/40 new assertions.
3. **`make test` runs cleanly from a fresh `make clean`** including the new test binary.
4. **`./fop --input data/helloworld.fo --output-dir scratch` still produces the same byte-exact PDF** as Phase 1's golden file.
5. **Every getter call returns a sensible value regardless of whether the property was set, inherited, or initial** — verified by test Group D + E.
6. **Memory: net allocation delta stays near Phase 1's ~85 unfreed count** (the persistent `g_fonts` registry). Phase 2 adds no new persistent globals.

## 12. Deferred to Phase 3+

- **Real layout integration**: Phase 3's Knuth-Plass line breaker reads the new typed getters. Phase 2 only defines the API; Phase 3 uses it.
- **Containing-block-aware percentage resolution**: Phase 3 layout has access to the box being filled; it can re-resolve percentages by calling a future `fo_props_get_length_mpt_in_context(p, id, container_width_mpt)` wrapper.
- **Correct em resolution for `font-size`** against the parent's font-size (currently uses a hard default).
- **Shorthand expansion**: deferred until the longhand properties are added in later phases.
- **Remaining ~75 properties** from the corpus: border, padding (longhands exist but unused), table, list, writing-mode, hyphenation, i18n, markers. Added when their consuming layout code is built.
- **Borderline properties** like `width`, `height`, `block-progression-dimension`, `inline-progression-dimension`: used by block-container and external-graphic which aren't in Phase 2-lite's consumer set.

## 13. Non-goals

- Byte-exact output match with Java FOP (deferred to Phase 7)
- Full XSL-FO 1.1 property compliance
- CSS-compatible inherit/initial keywords
- `calc()` or other expression-valued properties
- Fallback font-family lists (Helvetica, Arial, sans-serif)
- Color space management beyond sRGB
- Alpha blending in PDF output
