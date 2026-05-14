# c-fop Phase 2 — Typed Property System (Phase 2-lite) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace Phase 1's raw-string `fo_properties.c` skeleton with a real typed property system scoped to the 20 properties Phase 3 layout will actually read.

**Architecture:** Single-file rewrite of `fo_properties.{c,h}`, organized into 10 numbered sections (name table, enum constants, metadata table, length parser, color parser, custom parsers, parse dispatch, storage, typed getters, test exports). Tagged `prop_value_t` union with 8 kinds. Lazy inheritance walk via parent pointer. Eager absolute-length resolution; em/% stored as relative markers resolved in typed getters. No shorthand expansion in Phase 2-lite.

**Tech Stack:** C11, GNU Make. No new external dependencies.

**Design doc:** `docs/superpowers/specs/2026-04-07-c-fop-phase2-properties-design.md`

**Branch:** `feat/c-fop` (continuing from Phase 1 at commit `a675133`)

---

## File Structure

Files created or modified by Phase 2:

```
benchmarks/c-fop/
├── fo_properties.h               REWRITE (was 25 LOC → ~150 LOC)
├── fo_properties.c               REWRITE (was 43 LOC → ~540 LOC)
├── test_properties_main.c        NEW (~200 LOC)
├── fo_tree.c                     MODIFY (+3 lines)
├── test_fo_tree_main.c           MODIFY (±1 line)
└── Makefile                      MODIFY (+2 lines)
```

**Out of scope for this plan:**
- Shorthand expansion (margin, padding, border shorthands)
- Properties beyond the 20 listed in spec §2
- Phase 3 layout integration (this plan defines the API; Phase 3 uses it)
- Containing-block-aware percent resolution (Phase 3+)

---

## Task 1: Replace `fo_properties.h` with Phase 2 typed API

**Files:**
- Modify: `benchmarks/c-fop/fo_properties.h`

This task wholesale replaces the Phase 1 header with the Phase 2 public API: prop_id_t enum, prop_kind_t, prop_value_t, enum constants, opaque fo_property_set_t, public functions. No implementation yet — fo_properties.c still has the Phase 1 skeleton and will be replaced in Task 2. Until Task 2 lands, the build will be broken; that's acceptable as a scaffolding step because Tasks 1+2 commit together would be too large.

**Step 1:** Overwrite `benchmarks/c-fop/fo_properties.h` with this exact content:

```c
#ifndef CFOP_FO_PROPERTIES_H
#define CFOP_FO_PROPERTIES_H

#include "fop.h"

/* ======================================================================
 * Property identifiers.
 * Phase 2-lite: 20 properties covering fonts, colors, block geometry,
 * margins, and page masters. Other properties from the XSL-FO 1.1 spec
 * are accepted by set_from_attr (logged once and ignored) but not stored.
 * ====================================================================== */

typedef enum {
    PROP_UNKNOWN = 0,

    /* Fonts */
    PROP_FONT_FAMILY,
    PROP_FONT_SIZE,
    PROP_FONT_WEIGHT,
    PROP_LINE_HEIGHT,

    /* Colors */
    PROP_COLOR,
    PROP_BACKGROUND_COLOR,

    /* Block geometry */
    PROP_TEXT_ALIGN,
    PROP_START_INDENT,
    PROP_END_INDENT,
    PROP_SPACE_BEFORE,
    PROP_SPACE_AFTER,

    /* Margins */
    PROP_MARGIN_TOP,
    PROP_MARGIN_RIGHT,
    PROP_MARGIN_BOTTOM,
    PROP_MARGIN_LEFT,

    /* Page masters */
    PROP_MASTER_NAME,
    PROP_MASTER_REFERENCE,
    PROP_PAGE_HEIGHT,
    PROP_PAGE_WIDTH,
    PROP_FLOW_NAME,

    PROP__COUNT
} prop_id_t;

/* ======================================================================
 * Tagged value union.
 * ====================================================================== */

typedef enum {
    PVAL_NONE = 0,          /* sentinel: not set anywhere in the chain */
    PVAL_LENGTH,            /* resolved millipoints (int32) */
    PVAL_LENGTH_EM,         /* raw em × 1000, resolved lazily against font-size */
    PVAL_INT,               /* plain integer */
    PVAL_ENUM,              /* enum ordinal, see ENUM_* below */
    PVAL_COLOR,             /* 0xRRGGBBAA */
    PVAL_STRING,            /* owned heap string */
    PVAL_PERCENT            /* raw percent × 1000, resolved lazily in layout */
} prop_kind_t;

typedef struct prop_value {
    prop_kind_t kind;
    union {
        int32_t  length_mpt;         /* PVAL_LENGTH */
        int32_t  em_thousandths;     /* PVAL_LENGTH_EM: 1.5em → 1500 */
        int32_t  i;                  /* PVAL_INT */
        int32_t  enum_val;           /* PVAL_ENUM */
        uint32_t rgba;               /* PVAL_COLOR */
        char    *s;                  /* PVAL_STRING (owned) */
        int32_t  percent_thousandths;/* PVAL_PERCENT: 50% → 50000 */
    } u;
} prop_value_t;

/* ======================================================================
 * Enum value constants. Values are stable across properties; 0 is reserved
 * for unset. Numbered in blocks of 10 to leave room for future additions.
 * ====================================================================== */

#define ENUM_NORMAL   1
#define ENUM_BOLD     4
#define ENUM_LEFT    10
#define ENUM_RIGHT   11
#define ENUM_CENTER  12
#define ENUM_JUSTIFY 13
#define ENUM_START   14
#define ENUM_END     15

/* ======================================================================
 * Opaque property set type and public API.
 * ====================================================================== */

typedef struct fo_property_set fo_property_set_t;

fo_property_set_t *fo_props_new(void);
void               fo_props_free(fo_property_set_t *p);
void               fo_props_set_parent(fo_property_set_t *p, fo_property_set_t *parent);

/* Parse a (name, value) attribute pair and store the typed result.
 * Unknown names are silently ignored (with one-time log warning).
 * Parse errors on known names log a warning and leave the property unset.
 * NULL arguments are silently ignored. */
void fo_props_set_from_attr(fo_property_set_t *p, const char *name, const char *value);

/* Typed getters — each walks the inheritance chain, resolves em/percent
 * where applicable, and falls back to the initial value from the metadata
 * table. Each getter knows its expected value kind; a mismatch returns
 * a sensible default (0, NULL, black). */
int32_t     fo_props_get_length_mpt(const fo_property_set_t *p, prop_id_t id);
int32_t     fo_props_get_int(const fo_property_set_t *p, prop_id_t id);
int32_t     fo_props_get_enum(const fo_property_set_t *p, prop_id_t id);
uint32_t    fo_props_get_color(const fo_property_set_t *p, prop_id_t id);
const char *fo_props_get_string(const fo_property_set_t *p, prop_id_t id);

/* Untyped access for debug dumps and golden-file generation. Returns the
 * tagged value directly, or a PVAL_NONE sentinel if not set anywhere in
 * the inheritance chain AND no initial value is defined. */
prop_value_t fo_props_get_raw_value(const fo_property_set_t *p, prop_id_t id);

/* Name → id lookup. Linear scan of NAME_TABLE[]. Returns PROP_UNKNOWN on miss. */
prop_id_t fo_prop_id_from_name(const char *name);

#endif /* CFOP_FO_PROPERTIES_H */
```

**Step 2:** Verify the header parses standalone:

```bash
cd benchmarks/c-fop && cc -std=c11 -Wall -Wextra -Wpedantic -fsyntax-only -xc fo_properties.h
```

Expected: exit 0. No errors. No warnings.

**Step 3:** **No commit yet.** The build is broken because `fo_properties.c` still references the old `slots.name` / `slots.value` fields. Task 2 commits both files together.

---

## Task 2: Rewrite `fo_properties.c` — name table, metadata table, and storage scaffolding

**Files:**
- Modify: `benchmarks/c-fop/fo_properties.c`

This task replaces the entire Phase 1 `fo_properties.c` with a scaffold: the 10 section dividers, the name table (section 1), the enum constants that aren't in the header (section 2 — currently empty since all the enums are in the header), the metadata table with forward declarations of the custom parsers (section 3), empty stubs for all parsers and the dispatch (sections 4–7), the storage operations (section 8), the public API and typed getters (section 9), and the test-exports block (section 10).

After this task, the build links and `test_fo_tree_main` still passes (using the new API). Tasks 3–7 then fill in the empty stubs for parsers and getters.

**Step 1:** Overwrite `benchmarks/c-fop/fo_properties.c` with this exact content:

```c
/* fo_properties.c — Phase 2-lite typed property system.
 *
 * Organized into 10 sections (see dividers below). All property parsing
 * and inheritance logic lives in this single file to keep related code
 * together. Static helpers are exposed for unit testing via the
 * FO_PROPS_TEST_EXPORTS block at the bottom. */

#include "fo_properties.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <strings.h>  /* strcasecmp */

/* ======================================================================
 * 1. Name → prop_id table
 * ====================================================================== */

typedef struct { const char *name; prop_id_t id; } name_entry_t;

static const name_entry_t NAME_TABLE[] = {
    { "font-family",       PROP_FONT_FAMILY },
    { "font-size",         PROP_FONT_SIZE },
    { "font-weight",       PROP_FONT_WEIGHT },
    { "line-height",       PROP_LINE_HEIGHT },
    { "color",             PROP_COLOR },
    { "background-color",  PROP_BACKGROUND_COLOR },
    { "text-align",        PROP_TEXT_ALIGN },
    { "start-indent",      PROP_START_INDENT },
    { "end-indent",        PROP_END_INDENT },
    { "space-before",      PROP_SPACE_BEFORE },
    { "space-after",       PROP_SPACE_AFTER },
    { "margin-top",        PROP_MARGIN_TOP },
    { "margin-right",      PROP_MARGIN_RIGHT },
    { "margin-bottom",     PROP_MARGIN_BOTTOM },
    { "margin-left",       PROP_MARGIN_LEFT },
    { "master-name",       PROP_MASTER_NAME },
    { "master-reference",  PROP_MASTER_REFERENCE },
    { "page-height",       PROP_PAGE_HEIGHT },
    { "page-width",        PROP_PAGE_WIDTH },
    { "flow-name",         PROP_FLOW_NAME },
};

prop_id_t fo_prop_id_from_name(const char *name) {
    if (!name) return PROP_UNKNOWN;
    for (size_t i = 0; i < sizeof(NAME_TABLE)/sizeof(NAME_TABLE[0]); i++) {
        if (strcmp(NAME_TABLE[i].name, name) == 0) return NAME_TABLE[i].id;
    }
    return PROP_UNKNOWN;
}

/* ======================================================================
 * 2. Length/time conversion constants
 * ====================================================================== */

#define MPT_PER_POINT  1000
#define MPT_PER_PICA   12000
#define MPT_PER_INCH   72000
#define MPT_PER_CM     28346   /* 1 cm ≈ 28.3464567 pt, rounded */
#define MPT_PER_MM     2835    /* 1 mm ≈ 2.83464567 pt, rounded */
#define MPT_PER_PIXEL  750     /* 1 px = 1/96 in = 0.75 pt */

/* ======================================================================
 * 3. Metadata table
 * ====================================================================== */

/* Forward declarations for custom parsers (defined in section 6). */
static int parse_font_weight(const char *value, prop_value_t *out);
static int parse_text_align(const char *value, prop_value_t *out);
static int parse_line_height(const char *value, prop_value_t *out);

typedef struct prop_meta {
    const char   *name;
    prop_kind_t   kind;
    bool          inherited;
    prop_value_t  initial;
    int         (*parse)(const char *value, prop_value_t *out);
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

/* ======================================================================
 * 4. Length parser — stub, filled in by Task 3
 * ====================================================================== */

static int parse_length(const char *value, prop_value_t *out) {
    (void)value; (void)out;
    return -1;  /* stub: always fails until Task 3 */
}

/* ======================================================================
 * 5. Color parser — stub, filled in by Task 4
 * ====================================================================== */

static int parse_color(const char *value, prop_value_t *out) {
    (void)value; (void)out;
    return -1;  /* stub: always fails until Task 4 */
}

/* ======================================================================
 * 6. Custom parsers — stubs, filled in by Task 5
 * ====================================================================== */

static int parse_font_weight(const char *value, prop_value_t *out) {
    (void)value; (void)out;
    return -1;  /* stub: always fails until Task 5 */
}

static int parse_text_align(const char *value, prop_value_t *out) {
    (void)value; (void)out;
    return -1;  /* stub: always fails until Task 5 */
}

static int parse_line_height(const char *value, prop_value_t *out) {
    (void)value; (void)out;
    return -1;  /* stub: always fails until Task 5 */
}

/* ======================================================================
 * 7. Parse dispatch — stub, filled in by Task 6
 * ====================================================================== */

static int parse_value_for_id(prop_id_t id, const char *value, prop_value_t *out) {
    (void)id; (void)value; (void)out;
    return -1;  /* stub: always fails until Task 6 */
}

/* ======================================================================
 * 8. Storage operations
 * ====================================================================== */

struct fo_property_set {
    struct { prop_id_t id; prop_value_t val; } *slots;
    size_t n_slots;
    size_t cap_slots;
    struct fo_property_set *parent;
};

static void prop_value_free(prop_value_t *v) {
    if (v->kind == PVAL_STRING) {
        TRACKED_FREE(v->u.s);
        v->u.s = NULL;
    }
    v->kind = PVAL_NONE;
}

static void store_slot(fo_property_set_t *p, prop_id_t id, prop_value_t v) {
    /* Replace existing slot if present */
    for (size_t i = 0; i < p->n_slots; i++) {
        if (p->slots[i].id == id) {
            prop_value_free(&p->slots[i].val);
            p->slots[i].val = v;
            return;
        }
    }
    /* Grow if needed */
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

fo_property_set_t *fo_props_new(void) {
    return STAGE_CALLOC(FOP_STAGE_PROPS, 1, sizeof(fo_property_set_t));
}

void fo_props_free(fo_property_set_t *p) {
    if (!p) return;
    for (size_t i = 0; i < p->n_slots; i++) {
        prop_value_free(&p->slots[i].val);
    }
    TRACKED_FREE(p->slots);
    TRACKED_FREE(p);
}

void fo_props_set_parent(fo_property_set_t *p, fo_property_set_t *parent) {
    if (p) p->parent = parent;
}

/* ======================================================================
 * 9. Public API — fo_props_set_from_attr + typed getters
 * ====================================================================== */

void fo_props_set_from_attr(fo_property_set_t *p, const char *name, const char *value) {
    if (!p || !name || !value) return;
    prop_id_t id = fo_prop_id_from_name(name);
    if (id == PROP_UNKNOWN) return;  /* deferred properties silently ignored */

    prop_value_t v = {0};
    if (parse_value_for_id(id, value, &v) < 0) {
        fprintf(stderr, "[fo_properties] parse error: %s=\"%s\"\n", name, value);
        return;
    }
    store_slot(p, id, v);
}

prop_value_t fo_props_get_raw_value(const fo_property_set_t *p, prop_id_t id) {
    if (id <= PROP_UNKNOWN || id >= PROP__COUNT) {
        prop_value_t none = { PVAL_NONE, { .i = 0 } };
        return none;
    }
    const prop_meta_t *meta = &PROP_META[id];
    for (const fo_property_set_t *cur = p; cur;
         cur = meta->inherited ? cur->parent : NULL) {
        for (size_t i = 0; i < cur->n_slots; i++) {
            if (cur->slots[i].id == id) return cur->slots[i].val;
        }
        if (!meta->inherited) break;
    }
    return meta->initial;
}

int32_t fo_props_get_length_mpt(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    switch (v.kind) {
        case PVAL_LENGTH:
            return v.u.length_mpt;
        case PVAL_LENGTH_EM: {
            int32_t font_size_mpt = 12000;  /* ultimate default */
            if (id != PROP_FONT_SIZE) {
                font_size_mpt = fo_props_get_length_mpt(p, PROP_FONT_SIZE);
            }
            return (int32_t)((int64_t)v.u.em_thousandths * font_size_mpt / 1000);
        }
        case PVAL_PERCENT:
            return 0;  /* Phase 2-lite: no containing block context */
        case PVAL_INT:
            return v.u.i * MPT_PER_POINT;
        default:
            return 0;
    }
}

int32_t fo_props_get_int(const fo_property_set_t *p, prop_id_t id) {
    prop_value_t v = fo_props_get_raw_value(p, id);
    return (v.kind == PVAL_INT) ? v.u.i : 0;
}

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

/* ======================================================================
 * 10. Test exports (only compiled with -DFO_PROPS_TEST_EXPORTS)
 * ====================================================================== */

#ifdef FO_PROPS_TEST_EXPORTS
int cfop_test_parse_length(const char *v, prop_value_t *o)      { return parse_length(v, o); }
int cfop_test_parse_color(const char *v, prop_value_t *o)       { return parse_color(v, o); }
int cfop_test_parse_font_weight(const char *v, prop_value_t *o) { return parse_font_weight(v, o); }
int cfop_test_parse_text_align(const char *v, prop_value_t *o)  { return parse_text_align(v, o); }
int cfop_test_parse_line_height(const char *v, prop_value_t *o) { return parse_line_height(v, o); }
#endif
```

**Step 2:** Compile fo_properties.c standalone:

```bash
cd benchmarks/c-fop && cc -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -c fo_properties.c -o fo_properties.o
```

Expected: exit 0. No errors. No warnings. (Ignore `-Wunused-function` on the stub parsers — they're referenced via function pointers in PROP_META, so the compiler knows they're used.)

**Step 3:** Full build:

```bash
cd benchmarks/c-fop && make clean && make setup-data && make
```

Expected: `fop` binary builds cleanly. The only warning allowed is the pre-existing xml_parser warnings about `arena_grow` and `peek_at` being unused.

**Step 4:** Run all existing tests to confirm nothing regressed:

```bash
cd benchmarks/c-fop && make test
```

Expected: 
- test_xml_parser_main: 33/33
- test_fo_tree_main: 10/10 (might have 1 failure on `test_property_attribute_capture` because it calls `fo_props_get_raw` which no longer exists — if so, note it; Task 9 will fix that test)
- test_fonts_afm_main: 11/11
- test_pdf_writer_main: 9/9
- test-golden: OK helloworld

**Check for the `fo_props_get_raw` issue:** If `test_fo_tree_main` fails to compile because it calls `fo_props_get_raw`, that's expected. Proceed to Task 2a below to fix it minimally; full typed replacement happens in Task 9.

**Step 4a:** Inspect `test_fo_tree_main.c` for references to the removed API:

```bash
cd benchmarks/c-fop && grep -n 'fo_props_get_raw\|fo_props_set_from_attr' test_fo_tree_main.c fo_tree.c
```

Expected output will show:
- `fo_tree.c`: one call to `fo_props_set_from_attr` (still valid, API unchanged)
- `test_fo_tree_main.c`: one call to `fo_props_get_raw` (no longer exists)

**Step 4b:** Fix `test_fo_tree_main.c` to use the new typed getter. Replace the one call:

```c
const char *name = fo_props_get_raw(spm->props, "master-name");
```

with:

```c
const char *name = fo_props_get_string(spm->props, PROP_MASTER_NAME);
```

Also ensure `test_fo_tree_main.c` includes `fo_properties.h` (it should already, but verify).

**Step 5:** Rebuild and re-run the fo_tree test:

```bash
cd benchmarks/c-fop && make clean && make test_fo_tree_main && ./test_fo_tree_main
```

Expected: 10/10 tests pass. The master-name check now uses the typed string getter.

**Step 6:** Run the full suite again:

```bash
cd benchmarks/c-fop && make test
```

Expected: all 63 tests pass + golden OK. Note: Phase 2's typed property system exists but can't actually parse anything yet because all parsers are stubs returning -1. Any FO attribute in helloworld.fo will trigger `fprintf(stderr, "[fo_properties] parse error: ...")`. That's expected for this intermediate commit. The golden PDF still matches because placeholder layout doesn't read properties.

**Step 7:** Commit Tasks 1+2 together (they must land as one commit to keep the build green):

```bash
cd benchmarks
git add c-fop/fo_properties.h c-fop/fo_properties.c c-fop/test_fo_tree_main.c
git commit -m "feat(c-fop): Phase 2 scaffolding — typed property API and empty parsers"
```

---

## Task 3: Implement the length parser

**Files:**
- Modify: `benchmarks/c-fop/fo_properties.c` (section 4 — replace the stub)

**Step 1:** Replace the `parse_length` stub in section 4 with the real implementation:

```c
static int parse_length(const char *value, prop_value_t *out) {
    if (!value || !*value) return -1;

    /* Skip leading whitespace */
    while (*value == ' ' || *value == '\t') value++;

    /* Parse the numeric portion */
    char *endp;
    double num = strtod(value, &endp);
    if (endp == value) return -1;  /* no digits */

    /* Skip whitespace between number and unit */
    while (*endp == ' ' || *endp == '\t') endp++;

    /* Dispatch on unit suffix */
    if (strncmp(endp, "pt", 2) == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_POINT);
    } else if (strncmp(endp, "pc", 2) == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_PICA);
    } else if (strncmp(endp, "mm", 2) == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_MM);
    } else if (strncmp(endp, "cm", 2) == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_CM);
    } else if (strncmp(endp, "in", 2) == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_INCH);
    } else if (strncmp(endp, "px", 2) == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_PIXEL);
    } else if (strncmp(endp, "em", 2) == 0) {
        out->kind = PVAL_LENGTH_EM;
        out->u.em_thousandths = (int32_t)(num * 1000);
    } else if (*endp == '%') {
        out->kind = PVAL_PERCENT;
        out->u.percent_thousandths = (int32_t)(num * 1000);
    } else if (*endp == '\0') {
        /* Bare number defaults to pt (FOP convention) */
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_POINT);
    } else {
        return -1;  /* unknown unit */
    }
    return 0;
}
```

**Step 2:** Compile:

```bash
cd benchmarks/c-fop && cc -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -c fo_properties.c -o fo_properties.o
```

Expected: clean compile.

**Step 3:** Full build + existing test suite (unchanged expectations):

```bash
cd benchmarks/c-fop && make test
```

Expected: all 63 tests still pass + golden OK.

**Step 4:** Commit:

```bash
cd benchmarks
git add c-fop/fo_properties.c
git commit -m "feat(c-fop): implement length parser (pt/pc/mm/cm/in/px/em/%)"
```

---

## Task 4: Implement the color parser

**Files:**
- Modify: `benchmarks/c-fop/fo_properties.c` (section 5 — replace the stub)

**Step 1:** Replace the `parse_color` stub with the real implementation. Add the named color table and helper just above the function:

```c
/* ======================================================================
 * 5. Color parser
 * ====================================================================== */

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

static int parse_hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_color(const char *value, prop_value_t *out) {
    if (!value || !*value) return -1;

    if (value[0] == '#') {
        size_t len = strlen(value + 1);
        if (len == 3) {
            /* #rgb → rrggbb */
            int r = parse_hex_digit(value[1]);
            int g = parse_hex_digit(value[2]);
            int b = parse_hex_digit(value[3]);
            if (r < 0 || g < 0 || b < 0) return -1;
            out->kind = PVAL_COLOR;
            out->u.rgba = ((uint32_t)(r * 0x11) << 24) |
                          ((uint32_t)(g * 0x11) << 16) |
                          ((uint32_t)(b * 0x11) <<  8) |
                          0xFF;
            return 0;
        }
        if (len == 6) {
            int v[6];
            for (int i = 0; i < 6; i++) {
                v[i] = parse_hex_digit(value[1 + i]);
                if (v[i] < 0) return -1;
            }
            uint32_t r = (uint32_t)(v[0] * 16 + v[1]);
            uint32_t g = (uint32_t)(v[2] * 16 + v[3]);
            uint32_t b = (uint32_t)(v[4] * 16 + v[5]);
            out->kind = PVAL_COLOR;
            out->u.rgba = (r << 24) | (g << 16) | (b << 8) | 0xFF;
            return 0;
        }
        return -1;
    }

    if (strncmp(value, "rgb(", 4) == 0) {
        int r, g, b;
        if (sscanf(value + 4, "%d,%d,%d", &r, &g, &b) != 3) return -1;
        if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) return -1;
        out->kind = PVAL_COLOR;
        out->u.rgba = ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | 0xFF;
        return 0;
    }

    /* Named color lookup (case-insensitive) */
    for (size_t i = 0; i < sizeof(NAMED_COLORS)/sizeof(NAMED_COLORS[0]); i++) {
        if (strcasecmp(NAMED_COLORS[i].name, value) == 0) {
            out->kind = PVAL_COLOR;
            out->u.rgba = NAMED_COLORS[i].rgba;
            return 0;
        }
    }
    return -1;
}
```

**Step 2:** Compile:

```bash
cd benchmarks/c-fop && cc -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -c fo_properties.c -o fo_properties.o
```

Expected: clean.

**Step 3:** Full test suite:

```bash
cd benchmarks/c-fop && make test
```

Expected: all 63 tests still pass + golden OK.

**Step 4:** Commit:

```bash
cd benchmarks
git add c-fop/fo_properties.c
git commit -m "feat(c-fop): implement color parser (#rgb, #rrggbb, rgb(), named)"
```

---

## Task 5: Implement custom parsers (font-weight, text-align, line-height)

**Files:**
- Modify: `benchmarks/c-fop/fo_properties.c` (section 6 — replace the three stubs)

**Step 1:** Replace all three custom parser stubs with real implementations:

```c
/* ======================================================================
 * 6. Custom parsers — font-weight, text-align, line-height
 * ====================================================================== */

static int parse_font_weight(const char *value, prop_value_t *out) {
    if (!value) return -1;
    if (strcmp(value, "normal")  == 0) { out->kind = PVAL_ENUM; out->u.enum_val = ENUM_NORMAL; return 0; }
    if (strcmp(value, "bold")    == 0) { out->kind = PVAL_ENUM; out->u.enum_val = ENUM_BOLD;   return 0; }
    if (strcmp(value, "bolder")  == 0) { out->kind = PVAL_ENUM; out->u.enum_val = ENUM_BOLD;   return 0; }
    if (strcmp(value, "lighter") == 0) { out->kind = PVAL_ENUM; out->u.enum_val = ENUM_NORMAL; return 0; }
    /* Numeric weights 100..900: ≥600 → BOLD, else NORMAL */
    char *endp;
    long n = strtol(value, &endp, 10);
    if (endp > value && *endp == '\0') {
        out->kind = PVAL_ENUM;
        out->u.enum_val = (n >= 600) ? ENUM_BOLD : ENUM_NORMAL;
        return 0;
    }
    return -1;
}

static int parse_text_align(const char *value, prop_value_t *out) {
    if (!value) return -1;
    static const struct { const char *name; int32_t val; } vals[] = {
        { "left",    ENUM_LEFT },
        { "right",   ENUM_RIGHT },
        { "center",  ENUM_CENTER },
        { "justify", ENUM_JUSTIFY },
        { "start",   ENUM_START },
        { "end",     ENUM_END },
    };
    for (size_t i = 0; i < sizeof(vals)/sizeof(vals[0]); i++) {
        if (strcmp(vals[i].name, value) == 0) {
            out->kind = PVAL_ENUM;
            out->u.enum_val = vals[i].val;
            return 0;
        }
    }
    return -1;
}

static int parse_line_height(const char *value, prop_value_t *out) {
    if (!value || !*value) return -1;
    char *endp;
    double num = strtod(value, &endp);
    if (endp == value) return -1;
    while (*endp == ' ' || *endp == '\t') endp++;
    if (*endp == '\0') {
        /* Bare number → em multiplier */
        out->kind = PVAL_LENGTH_EM;
        out->u.em_thousandths = (int32_t)(num * 1000);
        return 0;
    }
    /* Otherwise delegate to the general length parser */
    return parse_length(value, out);
}
```

**Step 2:** Compile:

```bash
cd benchmarks/c-fop && cc -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -c fo_properties.c -o fo_properties.o
```

Expected: clean.

**Step 3:** Full test suite:

```bash
cd benchmarks/c-fop && make test
```

Expected: all 63 tests still pass + golden OK.

**Step 4:** Commit:

```bash
cd benchmarks
git add c-fop/fo_properties.c
git commit -m "feat(c-fop): implement custom parsers (font-weight, text-align, line-height)"
```

---

## Task 6: Implement parse dispatch

**Files:**
- Modify: `benchmarks/c-fop/fo_properties.c` (section 7 — replace the stub)

**Step 1:** Replace the `parse_value_for_id` stub with the real dispatch:

```c
/* ======================================================================
 * 7. Parse dispatch
 * ====================================================================== */

static int parse_value_for_id(prop_id_t id, const char *value, prop_value_t *out) {
    if (id <= PROP_UNKNOWN || id >= PROP__COUNT) return -1;
    const prop_meta_t *meta = &PROP_META[id];

    /* Custom parser overrides the type-based default */
    if (meta->parse) return meta->parse(value, out);

    switch (meta->kind) {
        case PVAL_LENGTH:
            return parse_length(value, out);
        case PVAL_COLOR:
            return parse_color(value, out);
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

**Step 2:** Compile:

```bash
cd benchmarks/c-fop && cc -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes -c fo_properties.c -o fo_properties.o
```

Expected: clean.

**Step 3:** Run the fop binary on helloworld.fo to verify parsing now works end-to-end:

```bash
cd benchmarks/c-fop && make && ./fop --input data/helloworld.fo --output-dir scratch --alloc-stats 2>&1 | head -20
```

Expected: 
- Pipeline runs without printing `[fo_properties] parse error:` messages (helloworld.fo's attributes — page-height, page-width, margin-*, master-name, master-reference, flow-name — all parse successfully now)
- `[fop] wrote scratch/helloworld.pdf` appears in output
- Allocation stats show `fo_properties` stage now has non-zero entries

**Step 4:** Verify the golden file still matches:

```bash
cd benchmarks/c-fop && ./tools/check_golden.sh
```

Expected: `OK helloworld` and `all golden files match`. Phase 1's placeholder layout still doesn't read properties, so the PDF bytes are unchanged.

**Step 5:** Full test suite:

```bash
cd benchmarks/c-fop && make test
```

Expected: all 63 tests + golden OK.

**Step 6:** Commit:

```bash
cd benchmarks
git add c-fop/fo_properties.c
git commit -m "feat(c-fop): implement parse dispatch, set_from_attr now functional"
```

---

## Task 7: Write `test_properties_main.c` — value parsing tests

**Files:**
- Create: `benchmarks/c-fop/test_properties_main.c`

This task creates the test file with Group A (value parsing) and Group B (name lookup) tests. Groups C, D, E are added in Task 8 once the Makefile rule is in place and we've confirmed the test exports work. Total for this task: ~14 test functions, ~25 assertions.

**Step 1:** Create `benchmarks/c-fop/test_properties_main.c`:

```c
/* test_properties_main.c — unit tests for fo_properties.
 *
 * Compiled with -DFO_PROPS_TEST_EXPORTS so the static parsers inside
 * fo_properties.c are re-exported as cfop_test_* symbols. */

#include "fo_properties.h"
#include "fop.h"
#include <stdio.h>
#include <string.h>

/* These symbols are exported by fo_properties.c only when
 * FO_PROPS_TEST_EXPORTS is defined at compile time. */
int cfop_test_parse_length(const char *v, prop_value_t *o);
int cfop_test_parse_color(const char *v, prop_value_t *o);
int cfop_test_parse_font_weight(const char *v, prop_value_t *o);
int cfop_test_parse_text_align(const char *v, prop_value_t *o);
int cfop_test_parse_line_height(const char *v, prop_value_t *o);

static int g_fail = 0, g_total = 0;

#define EXPECT_EQ_INT(a, b, msg) do { \
    g_total++; long _a = (long)(a), _b = (long)(b); \
    if (_a != _b) { fprintf(stderr, "  FAIL: %s: got %ld, expected %ld\n", (msg), _a, _b); g_fail++; } \
} while (0)

#define EXPECT_EQ_STR(a, b, msg) do { \
    g_total++; \
    if (!(a) || !(b) || strcmp((a), (b)) != 0) { \
        fprintf(stderr, "  FAIL: %s: got '%s' expected '%s'\n", (msg), (a)?(a):"(null)", (b)?(b):"(null)"); g_fail++; \
    } \
} while (0)

/* ---- Group A: Value parsing ---- */

static void test_parse_length_pt(void) {
    fprintf(stderr, "test_parse_length_pt\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("12pt", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.kind, PVAL_LENGTH, "kind");
    EXPECT_EQ_INT(v.u.length_mpt, 12000, "12pt → 12000 mpt");
}

static void test_parse_length_cm(void) {
    fprintf(stderr, "test_parse_length_cm\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("2cm", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.kind, PVAL_LENGTH, "kind");
    /* 2 cm × 28346 mpt/cm = 56692 mpt */
    EXPECT_EQ_INT(v.u.length_mpt, 56692, "2cm → 56692 mpt");
}

static void test_parse_length_in(void) {
    fprintf(stderr, "test_parse_length_in\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("1in", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.u.length_mpt, 72000, "1in → 72000 mpt");
}

static void test_parse_length_em(void) {
    fprintf(stderr, "test_parse_length_em\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("1.5em", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.kind, PVAL_LENGTH_EM, "kind is em");
    EXPECT_EQ_INT(v.u.em_thousandths, 1500, "1.5em → 1500");
}

static void test_parse_length_percent(void) {
    fprintf(stderr, "test_parse_length_percent\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("50%", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.kind, PVAL_PERCENT, "kind is percent");
    EXPECT_EQ_INT(v.u.percent_thousandths, 50000, "50% → 50000");
}

static void test_parse_length_bare(void) {
    fprintf(stderr, "test_parse_length_bare\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("10", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.u.length_mpt, 10000, "10 (bare) → 10000 mpt");
}

static void test_parse_length_malformed(void) {
    fprintf(stderr, "test_parse_length_malformed\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_length("abc", &v), -1, "rejects non-numeric");
    EXPECT_EQ_INT(cfop_test_parse_length("", &v), -1, "rejects empty");
    EXPECT_EQ_INT(cfop_test_parse_length("12xy", &v), -1, "rejects unknown unit");
}

static void test_parse_color_hex6(void) {
    fprintf(stderr, "test_parse_color_hex6\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_color("#ff0000", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.kind, PVAL_COLOR, "kind");
    EXPECT_EQ_INT(v.u.rgba, 0xFF0000FF, "#ff0000");
}

static void test_parse_color_hex3(void) {
    fprintf(stderr, "test_parse_color_hex3\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_color("#f00", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.u.rgba, 0xFF0000FF, "#f00 → 0xFF0000FF");
}

static void test_parse_color_rgb_func(void) {
    fprintf(stderr, "test_parse_color_rgb_func\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_color("rgb(128,64,32)", &v), 0, "parse ok");
    EXPECT_EQ_INT(v.u.rgba, 0x804020FF, "rgb(128,64,32)");
}

static void test_parse_color_named(void) {
    fprintf(stderr, "test_parse_color_named\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_color("red", &v), 0, "red parses");
    EXPECT_EQ_INT(v.u.rgba, 0xFF0000FF, "red RGBA");
    EXPECT_EQ_INT(cfop_test_parse_color("transparent", &v), 0, "transparent parses");
    EXPECT_EQ_INT(v.u.rgba, 0x00000000, "transparent RGBA");
}

static void test_parse_font_weight(void) {
    fprintf(stderr, "test_parse_font_weight\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_font_weight("bold", &v), 0, "bold parses");
    EXPECT_EQ_INT(v.u.enum_val, ENUM_BOLD, "bold → ENUM_BOLD");
    EXPECT_EQ_INT(cfop_test_parse_font_weight("700", &v), 0, "700 parses");
    EXPECT_EQ_INT(v.u.enum_val, ENUM_BOLD, "700 → ENUM_BOLD");
    EXPECT_EQ_INT(cfop_test_parse_font_weight("300", &v), 0, "300 parses");
    EXPECT_EQ_INT(v.u.enum_val, ENUM_NORMAL, "300 → ENUM_NORMAL");
}

static void test_parse_text_align(void) {
    fprintf(stderr, "test_parse_text_align\n");
    prop_value_t v = {0};
    EXPECT_EQ_INT(cfop_test_parse_text_align("center", &v), 0, "center parses");
    EXPECT_EQ_INT(v.u.enum_val, ENUM_CENTER, "center → ENUM_CENTER");
    EXPECT_EQ_INT(cfop_test_parse_text_align("bogus", &v), -1, "rejects unknown");
}

/* ---- Group B: Name lookup ---- */

static void test_name_lookup(void) {
    fprintf(stderr, "test_name_lookup\n");
    EXPECT_EQ_INT(fo_prop_id_from_name("font-size"), PROP_FONT_SIZE, "font-size");
    EXPECT_EQ_INT(fo_prop_id_from_name("margin-top"), PROP_MARGIN_TOP, "margin-top");
    EXPECT_EQ_INT(fo_prop_id_from_name("unknown-property"), PROP_UNKNOWN, "unknown → PROP_UNKNOWN");
}

int main(void) {
    /* Group A: value parsing */
    test_parse_length_pt();
    test_parse_length_cm();
    test_parse_length_in();
    test_parse_length_em();
    test_parse_length_percent();
    test_parse_length_bare();
    test_parse_length_malformed();
    test_parse_color_hex6();
    test_parse_color_hex3();
    test_parse_color_rgb_func();
    test_parse_color_named();
    test_parse_font_weight();
    test_parse_text_align();

    /* Group B: name lookup */
    test_name_lookup();

    fprintf(stderr, "\n%d/%d tests passed\n", g_total - g_fail, g_total);
    return g_fail == 0 ? 0 : 1;
}
```

**Step 2:** **No commit yet.** The test file references `cfop_test_*` symbols that don't link until the Makefile rule is added in Task 8. Task 8 also commits this file.

---

## Task 8: Add Makefile rule and verify parsing/lookup tests pass

**Files:**
- Modify: `benchmarks/c-fop/Makefile`

**Step 1:** Add `test_properties_main` to the `TESTS` variable. Find this line:

```make
TESTS = test_xml_parser_main test_fo_tree_main test_fonts_afm_main test_pdf_writer_main
```

Replace with:

```make
TESTS = test_xml_parser_main test_fo_tree_main test_properties_main test_fonts_afm_main test_pdf_writer_main
```

**Step 2:** Add the build rule for `test_properties_main`. Find the existing test rules section (look for `test_xml_parser_main: test_xml_parser_main.c xml_parser.o alloc_track.o`). Add this rule right before the `test-unit:` target:

```make
test_properties_main: test_properties_main.c fo_properties.c alloc_track.o
	$(CC) $(CFLAGS) -DFO_PROPS_TEST_EXPORTS -o $@ $^ $(LDLIBS)
```

Note: this rule compiles `fo_properties.c` (not `.o`) directly with the `-DFO_PROPS_TEST_EXPORTS` flag so the static parsers are re-exported. The normal `fo_properties.o` build used by the `fop` binary does NOT have this flag, so the parsers stay private in production.

**Step 3:** Build the test binary:

```bash
cd benchmarks/c-fop && make test_properties_main
```

Expected: compiles and links. The link step includes `fo_properties.c` directly (not `fo_properties.o`).

**Step 4:** Run the test:

```bash
cd benchmarks/c-fop && ./test_properties_main
```

Expected: `N/N tests passed` where N is ~25 (13 test functions with multiple assertions each). Every test should pass.

If any length parser assertion fails on the cm conversion (expected 56692 but got something else), check the `MPT_PER_CM` constant — the plan uses 28346 which gives `2 * 28346 = 56692`. Don't change the constant; the test is the authoritative check of the conversion factor.

**Step 5:** Full test suite:

```bash
cd benchmarks/c-fop && make test
```

Expected:
- test_xml_parser_main: 33/33
- test_fo_tree_main: 10/10
- test_properties_main: ~25/25 (new)
- test_fonts_afm_main: 11/11
- test_pdf_writer_main: 9/9
- test-golden: OK helloworld
- all golden files match

**Step 6:** Commit:

```bash
cd benchmarks
git add c-fop/Makefile c-fop/test_properties_main.c
git commit -m "test(c-fop): add property parser unit tests (groups A+B)"
```

---

## Task 9: Add storage and initial-value tests to test_properties_main.c

**Files:**
- Modify: `benchmarks/c-fop/test_properties_main.c`

This task adds Group C (storage set/get round-trip) and Group D (initial values) tests — ~10 assertions across 10 test functions.

**Step 1:** Add these test functions to `test_properties_main.c`, placing them after `test_name_lookup` and before `int main(void)`:

```c
/* ---- Group C: Storage ---- */

static void test_set_and_get_length(void) {
    fprintf(stderr, "test_set_and_get_length\n");
    fo_property_set_t *p = fo_props_new();
    fo_props_set_from_attr(p, "font-size", "14pt");
    EXPECT_EQ_INT(fo_props_get_length_mpt(p, PROP_FONT_SIZE), 14000, "14pt");
    fo_props_free(p);
}

static void test_set_and_get_color(void) {
    fprintf(stderr, "test_set_and_get_color\n");
    fo_property_set_t *p = fo_props_new();
    fo_props_set_from_attr(p, "color", "#00ff00");
    EXPECT_EQ_INT(fo_props_get_color(p, PROP_COLOR), 0x00FF00FF, "green");
    fo_props_free(p);
}

static void test_set_and_get_string(void) {
    fprintf(stderr, "test_set_and_get_string\n");
    fo_property_set_t *p = fo_props_new();
    fo_props_set_from_attr(p, "font-family", "Times");
    EXPECT_EQ_STR(fo_props_get_string(p, PROP_FONT_FAMILY), "Times", "family");
    fo_props_free(p);
}

static void test_replace_slot(void) {
    fprintf(stderr, "test_replace_slot\n");
    fo_property_set_t *p = fo_props_new();
    fo_props_set_from_attr(p, "font-size", "12pt");
    fo_props_set_from_attr(p, "font-size", "14pt");
    EXPECT_EQ_INT(fo_props_get_length_mpt(p, PROP_FONT_SIZE), 14000, "replaced");
    fo_props_free(p);
}

static void test_unknown_attribute_ignored(void) {
    fprintf(stderr, "test_unknown_attribute_ignored\n");
    fo_property_set_t *p = fo_props_new();
    fo_props_set_from_attr(p, "padding-top", "5pt");  /* deferred — not in 20 */
    /* No way to observe it's ignored externally; instead verify that
     * font-size (which IS in the 20) still defaults to initial. */
    EXPECT_EQ_INT(fo_props_get_length_mpt(p, PROP_FONT_SIZE), 12000, "initial 12pt");
    fo_props_free(p);
}

/* ---- Group D: Initial values ---- */

static void test_initial_font_size(void) {
    fprintf(stderr, "test_initial_font_size\n");
    fo_property_set_t *p = fo_props_new();
    EXPECT_EQ_INT(fo_props_get_length_mpt(p, PROP_FONT_SIZE), 12000, "initial 12pt");
    fo_props_free(p);
}

static void test_initial_color_black(void) {
    fprintf(stderr, "test_initial_color_black\n");
    fo_property_set_t *p = fo_props_new();
    EXPECT_EQ_INT(fo_props_get_color(p, PROP_COLOR), 0x000000FF, "initial black");
    fo_props_free(p);
}

static void test_initial_background_transparent(void) {
    fprintf(stderr, "test_initial_background_transparent\n");
    fo_property_set_t *p = fo_props_new();
    EXPECT_EQ_INT(fo_props_get_color(p, PROP_BACKGROUND_COLOR), 0x00000000, "initial transparent");
    fo_props_free(p);
}

static void test_initial_text_align_start(void) {
    fprintf(stderr, "test_initial_text_align_start\n");
    fo_property_set_t *p = fo_props_new();
    EXPECT_EQ_INT(fo_props_get_enum(p, PROP_TEXT_ALIGN), ENUM_START, "initial start");
    fo_props_free(p);
}

static void test_initial_margin_zero(void) {
    fprintf(stderr, "test_initial_margin_zero\n");
    fo_property_set_t *p = fo_props_new();
    EXPECT_EQ_INT(fo_props_get_length_mpt(p, PROP_MARGIN_TOP), 0, "initial 0");
    fo_props_free(p);
}
```

**Step 2:** Update `main()` to call the new tests. Replace the existing `main()` with:

```c
int main(void) {
    /* Group A: value parsing */
    test_parse_length_pt();
    test_parse_length_cm();
    test_parse_length_in();
    test_parse_length_em();
    test_parse_length_percent();
    test_parse_length_bare();
    test_parse_length_malformed();
    test_parse_color_hex6();
    test_parse_color_hex3();
    test_parse_color_rgb_func();
    test_parse_color_named();
    test_parse_font_weight();
    test_parse_text_align();

    /* Group B: name lookup */
    test_name_lookup();

    /* Group C: storage */
    test_set_and_get_length();
    test_set_and_get_color();
    test_set_and_get_string();
    test_replace_slot();
    test_unknown_attribute_ignored();

    /* Group D: initial values */
    test_initial_font_size();
    test_initial_color_black();
    test_initial_background_transparent();
    test_initial_text_align_start();
    test_initial_margin_zero();

    fprintf(stderr, "\n%d/%d tests passed\n", g_total - g_fail, g_total);
    return g_fail == 0 ? 0 : 1;
}
```

**Step 3:** Rebuild and run:

```bash
cd benchmarks/c-fop && make test_properties_main && ./test_properties_main
```

Expected: `N/N tests passed` where N is now ~35 (13 from Group A + 1 from Group B + 5 from Group C + 5 from Group D, each with multiple assertions).

**Step 4:** Commit:

```bash
cd benchmarks
git add c-fop/test_properties_main.c
git commit -m "test(c-fop): add storage and initial-value tests (groups C+D)"
```

---

## Task 10: Add inheritance tests + wire fo_tree parent pointer

**Files:**
- Modify: `benchmarks/c-fop/test_properties_main.c`
- Modify: `benchmarks/c-fop/fo_tree.c`

This task adds Group E (inheritance) tests and the 3-line change to `fo_tree.c` that sets the parent pointer on each new FO node. Both changes land in one commit because the fo_tree change enables the existing fo_tree tests to still work with inherited properties if anyone adds such a test later, and the inheritance unit tests here exercise the same code path directly via `fo_props_set_parent`.

**Step 1:** Add these test functions to `test_properties_main.c`, after the Group D tests and before `int main(void)`:

```c
/* ---- Group E: Inheritance ---- */

static void test_inherit_font_size(void) {
    fprintf(stderr, "test_inherit_font_size\n");
    fo_property_set_t *parent = fo_props_new();
    fo_property_set_t *child  = fo_props_new();
    fo_props_set_parent(child, parent);

    fo_props_set_from_attr(parent, "font-size", "18pt");
    EXPECT_EQ_INT(fo_props_get_length_mpt(child, PROP_FONT_SIZE), 18000, "child inherits 18pt");

    fo_props_free(parent);
    fo_props_free(child);
}

static void test_inherit_color(void) {
    fprintf(stderr, "test_inherit_color\n");
    fo_property_set_t *parent = fo_props_new();
    fo_property_set_t *child  = fo_props_new();
    fo_props_set_parent(child, parent);

    fo_props_set_from_attr(parent, "color", "red");
    EXPECT_EQ_INT(fo_props_get_color(child, PROP_COLOR), 0xFF0000FF, "child inherits red");

    fo_props_free(parent);
    fo_props_free(child);
}

static void test_child_override(void) {
    fprintf(stderr, "test_child_override\n");
    fo_property_set_t *parent = fo_props_new();
    fo_property_set_t *child  = fo_props_new();
    fo_props_set_parent(child, parent);

    fo_props_set_from_attr(parent, "font-size", "12pt");
    fo_props_set_from_attr(child,  "font-size", "24pt");
    EXPECT_EQ_INT(fo_props_get_length_mpt(child,  PROP_FONT_SIZE), 24000, "child wins");
    EXPECT_EQ_INT(fo_props_get_length_mpt(parent, PROP_FONT_SIZE), 12000, "parent unchanged");

    fo_props_free(parent);
    fo_props_free(child);
}

static void test_noninherited_not_inherited(void) {
    fprintf(stderr, "test_noninherited_not_inherited\n");
    fo_property_set_t *parent = fo_props_new();
    fo_property_set_t *child  = fo_props_new();
    fo_props_set_parent(child, parent);

    fo_props_set_from_attr(parent, "margin-top", "10pt");
    /* margin-top is NOT inherited; child should get initial 0 */
    EXPECT_EQ_INT(fo_props_get_length_mpt(child, PROP_MARGIN_TOP), 0, "margin not inherited");

    fo_props_free(parent);
    fo_props_free(child);
}

static void test_em_resolves_against_inherited_font_size(void) {
    fprintf(stderr, "test_em_resolves_against_inherited_font_size\n");
    fo_property_set_t *parent = fo_props_new();
    fo_property_set_t *child  = fo_props_new();
    fo_props_set_parent(child, parent);

    fo_props_set_from_attr(parent, "font-size",   "20pt");
    fo_props_set_from_attr(child,  "line-height", "1.5em");
    /* child's line-height = 1.5 × 20pt = 30pt = 30000 mpt */
    EXPECT_EQ_INT(fo_props_get_length_mpt(child, PROP_LINE_HEIGHT), 30000, "1.5em of 20pt");

    fo_props_free(parent);
    fo_props_free(child);
}

static void test_deep_inheritance_chain(void) {
    fprintf(stderr, "test_deep_inheritance_chain\n");
    fo_property_set_t *grandparent = fo_props_new();
    fo_property_set_t *parent      = fo_props_new();
    fo_property_set_t *child       = fo_props_new();
    fo_props_set_parent(parent, grandparent);
    fo_props_set_parent(child,  parent);

    fo_props_set_from_attr(grandparent, "font-family", "Times");
    EXPECT_EQ_STR(fo_props_get_string(child, PROP_FONT_FAMILY), "Times", "3-level inherit");

    fo_props_free(grandparent);
    fo_props_free(parent);
    fo_props_free(child);
}
```

**Step 2:** Update `main()` to call the Group E tests. In `main()`, add after the Group D calls and before the final `fprintf`:

```c
    /* Group E: inheritance */
    test_inherit_font_size();
    test_inherit_color();
    test_child_override();
    test_noninherited_not_inherited();
    test_em_resolves_against_inherited_font_size();
    test_deep_inheritance_chain();
```

**Step 3:** Update `benchmarks/c-fop/fo_tree.c` to set the parent pointer when appending a child. Find the `XML_EV_START_ELEM` case in `on_event`. The existing code looks like:

```c
            if (b->current) fo_node_append_child(b->current, n);
            else            b->root = n;
            b->current = n;
```

Replace with:

```c
            if (b->current) {
                fo_node_append_child(b->current, n);
                if (n->props && b->current->props) {
                    fo_props_set_parent(n->props, b->current->props);
                }
            } else {
                b->root = n;
            }
            b->current = n;
```

**Step 4:** Rebuild everything:

```bash
cd benchmarks/c-fop && make clean && make setup-data && make && make test
```

Expected:
- Clean compile, no warnings
- test_xml_parser_main: 33/33
- test_fo_tree_main: 10/10
- test_properties_main: ~41/41 (35 existing + 6 new inheritance tests with multiple assertions each)
- test_fonts_afm_main: 11/11
- test_pdf_writer_main: 9/9
- test-golden: OK helloworld

**Step 5:** Run the fop binary end-to-end to confirm the parent-pointer wiring doesn't break anything:

```bash
cd benchmarks/c-fop && ./fop --input data/helloworld.fo --output-dir scratch --alloc-stats 2>&1 | head -15
```

Expected: pipeline runs, `[fop] wrote scratch/helloworld.pdf`, no parse errors.

**Step 6:** Verify the golden file still matches:

```bash
cd benchmarks/c-fop && ./tools/check_golden.sh
```

Expected: `OK helloworld`, `all golden files match`.

**Step 7:** Commit:

```bash
cd benchmarks
git add c-fop/test_properties_main.c c-fop/fo_tree.c
git commit -m "feat(c-fop): wire property inheritance parent pointer + add inheritance tests"
```

---

## Task 11: Phase 2 completion checkpoint

**Files:**
- None (verification only)

**Step 1:** Clean-slate full build + test:

```bash
cd benchmarks/c-fop && make clean && make setup-data && make && make test
```

Expected output summary:
```
cc ... (all objects built)
==> test_xml_parser_main
33/33 tests passed
==> test_fo_tree_main
10/10 tests passed
==> test_properties_main
~41/41 tests passed
==> test_fonts_afm_main
11/11 tests passed
==> test_pdf_writer_main
9/9 tests passed
./tools/check_golden.sh
  OK   helloworld
all golden files match
```

**Step 2:** Run the binary with allocation stats to confirm Phase 2's fo_properties stage is now active:

```bash
cd benchmarks/c-fop && ./fop --input data/helloworld.fo --output-dir scratch --alloc-stats
```

Expected: `fo_properties` stage has a non-zero alloc count (previously it was nonzero in Phase 1 too, but for raw-string copies; Phase 2 counts for typed storage + strdup for string values).

**Step 3:** Confirm git state is clean except for build artifacts:

```bash
cd benchmarks && git status --short c-fop/
```

Expected: only untracked `*.o`, `test_*_main` binaries, `test_*_main.dSYM/`, `fop`, `scratch/*.pdf`, `data` symlink — all already gitignored.

**Step 4:** Confirm the Phase 2 commit series:

```bash
cd benchmarks && git log --oneline feat/c-fop ^master -- c-fop/fo_properties.c c-fop/fo_properties.h c-fop/test_properties_main.c c-fop/fo_tree.c | head -15
```

Expected: commits from Tasks 2–10 visible in the output, plus earlier Phase 1 commits for fo_properties and fo_tree.

**Step 5:** No commit for Task 11 — it's a verification checkpoint only.

---

## Self-Review

### Spec coverage check

Walking through each section of the spec and mapping to tasks:

- **§1 Purpose and scope** — no code, no task needed.
- **§2 The 20 properties** — Task 2 defines the enum in the header and the PROP_META table in fo_properties.c. ✓
- **§3 Architecture and file layout** — Task 2 lays out the 10 sections with dividers. ✓
- **§4 Data structures (PROP_META table, enum constants, prop_value_t union)** — Task 1 (header) + Task 2 (metadata table). ✓
- **§5 Value parsing** — Task 3 (length), Task 4 (color), Task 5 (custom parsers), Task 6 (dispatch). ✓
- **§6 Inheritance and typed getters** — Task 2 (typed getters scaffolding, fully implemented in the same task because they don't depend on parsers). ✓
- **§7 Storage lifecycle** — Task 2 (store_slot, prop_value_free, fo_props_free). ✓
- **§8 fo_tree.c changes** — Task 10 (parent pointer). ✓
- **§9 Testing** — Task 7 (Group A+B), Task 9 (Groups C+D), Task 10 (Group E). ✓
- **§10 Error handling** — Task 6 (parse_value_for_id returns -1, set_from_attr logs and returns), Task 2 (OOM-safe store_slot). ✓
- **§11 Success criteria** — Task 11 verifies all six success criteria.
- **§12 Deferred to Phase 3+** — no code, noted for future.
- **§13 Non-goals** — no code.

All spec sections are covered.

### Placeholder scan

Searched for: TBD, TODO, FIXME, "implement later", "fill in", "similar to", "add appropriate", "handle edge cases".

Only matches are legitimate: Task 2's code has `/* stub: always fails until Task N */` comments on the parser placeholders. These are the intentional scaffolding markers that get replaced in Tasks 3–6.

### Type consistency check

- `prop_id_t` declared in Task 1 header, used consistently in all later tasks
- `prop_value_t` declared in Task 1, union field names (`length_mpt`, `em_thousandths`, `i`, `enum_val`, `rgba`, `s`, `percent_thousandths`) match across tasks
- `fo_property_set_t` opaque in header, struct defined in Task 2, never redefined
- Function signatures match between header (Task 1) and implementation (Task 2): `fo_props_new`, `fo_props_free`, `fo_props_set_parent`, `fo_props_set_from_attr`, `fo_props_get_*`, `fo_props_get_raw_value`, `fo_prop_id_from_name`
- Test exports use `cfop_test_parse_*` prefix consistently in Task 2's conditional block and Task 7's declarations
- `ENUM_*` constants defined once in Task 1 header, referenced in Tasks 3, 5, 7, 9, 10

No inconsistencies found.

### Tests match code they exercise

- Task 3's length parser → Task 7's length tests
- Task 4's color parser → Task 7's color tests
- Task 5's custom parsers → Task 7's font-weight and text-align tests
- Task 6's dispatch → Tasks 9 (storage) and 10 (inheritance) exercise it via `fo_props_set_from_attr`
- Task 2's typed getters → Tasks 9 (initial values) and 10 (inheritance) exercise them

No orphan tests, no untested code paths in the critical parsing and inheritance logic.

---

## Summary

**11 tasks, ~40 commits' worth of code** (each task commits once, except Task 1+2 which commit together, and Task 11 which is verification-only).

**Estimated wall-time to execute**: tasks are mechanical enough that a well-focused pass should land ~1 per 5–15 minutes, plus verification. Critical tasks are Task 2 (largest code drop, ~300 LOC) and Tasks 3–6 (parsers, each ~50–100 LOC).

**Phase 2 success means:**
1. All existing Phase 1 tests pass (63 assertions)
2. New `test_properties_main` passes (~41 assertions)
3. `helloworld.pdf` golden file unchanged byte-exact
4. `./fop --alloc-stats` shows non-zero `fo_properties` stage
5. No warnings beyond the known xml_parser unused-function warnings
6. Phase 3 can start consuming the typed getter API without further changes to Phase 2 code
