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
 * 4. Length parser — CSS units → millipoints
 * ====================================================================== */

static int parse_length(const char *value, prop_value_t *out) {
    if (!value || !*value) return -1;
    char *end = NULL;
    double num = strtod(value, &end);
    if (end == value) return -1;

    while (*end == ' ') end++;

    if (*end == '\0' || strcmp(end, "pt") == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_POINT);
    } else if (strcmp(end, "cm") == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_CM);
    } else if (strcmp(end, "mm") == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_MM);
    } else if (strcmp(end, "in") == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_INCH);
    } else if (strcmp(end, "pc") == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_PICA);
    } else if (strcmp(end, "px") == 0) {
        out->kind = PVAL_LENGTH;
        out->u.length_mpt = (int32_t)(num * MPT_PER_PIXEL);
    } else if (strcmp(end, "em") == 0) {
        out->kind = PVAL_LENGTH_EM;
        out->u.em_thousandths = (int32_t)(num * 1000);
    } else if (strcmp(end, "%") == 0) {
        out->kind = PVAL_PERCENT;
        out->u.percent_thousandths = (int32_t)(num * 1000);
    } else {
        return -1;
    }
    return 0;
}

/* ======================================================================
 * 5. Color parser — #RRGGBB / #RGB / named colors → RGBA
 * ====================================================================== */

static int parse_color(const char *value, prop_value_t *out) {
    if (!value || !*value) return -1;
    out->kind = PVAL_COLOR;

    if (value[0] == '#') {
        unsigned r, g, b;
        int len = (int)strlen(value + 1);
        if (len == 6 && sscanf(value, "#%02x%02x%02x", &r, &g, &b) == 3) {
            out->u.rgba = (r << 24) | (g << 16) | (b << 8) | 0xFF;
            return 0;
        }
        if (len == 3 && sscanf(value, "#%1x%1x%1x", &r, &g, &b) == 3) {
            r *= 17; g *= 17; b *= 17;
            out->u.rgba = (r << 24) | (g << 16) | (b << 8) | 0xFF;
            return 0;
        }
        return -1;
    }
    if (strcmp(value, "black") == 0)       { out->u.rgba = 0x000000FF; return 0; }
    if (strcmp(value, "white") == 0)       { out->u.rgba = 0xFFFFFFFF; return 0; }
    if (strcmp(value, "transparent") == 0) { out->u.rgba = 0x00000000; return 0; }
    if (strcmp(value, "red") == 0)         { out->u.rgba = 0xFF0000FF; return 0; }
    if (strcmp(value, "green") == 0)       { out->u.rgba = 0x008000FF; return 0; }
    if (strcmp(value, "blue") == 0)        { out->u.rgba = 0x0000FFFF; return 0; }
    return -1;
}

/* ======================================================================
 * 6. Custom keyword parsers
 * ====================================================================== */

static int parse_font_weight(const char *value, prop_value_t *out) {
    if (!value) return -1;
    out->kind = PVAL_ENUM;
    if (strcmp(value, "normal") == 0 || strcmp(value, "400") == 0)
        { out->u.enum_val = ENUM_NORMAL; return 0; }
    if (strcmp(value, "bold") == 0 || strcmp(value, "700") == 0)
        { out->u.enum_val = ENUM_BOLD; return 0; }
    return -1;
}

static int parse_text_align(const char *value, prop_value_t *out) {
    if (!value) return -1;
    out->kind = PVAL_ENUM;
    if (strcmp(value, "left") == 0)    { out->u.enum_val = ENUM_LEFT;    return 0; }
    if (strcmp(value, "right") == 0)   { out->u.enum_val = ENUM_RIGHT;   return 0; }
    if (strcmp(value, "center") == 0)  { out->u.enum_val = ENUM_CENTER;  return 0; }
    if (strcmp(value, "justify") == 0) { out->u.enum_val = ENUM_JUSTIFY; return 0; }
    if (strcmp(value, "start") == 0)   { out->u.enum_val = ENUM_START;   return 0; }
    if (strcmp(value, "end") == 0)     { out->u.enum_val = ENUM_END;     return 0; }
    return -1;
}

static int parse_line_height(const char *value, prop_value_t *out) {
    if (!value || !*value) return -1;
    if (strcmp(value, "normal") == 0) {
        out->kind = PVAL_LENGTH_EM;
        out->u.em_thousandths = 1200;
        return 0;
    }
    return parse_length(value, out);
}

/* ======================================================================
 * 7. Parse dispatch — routes (id, value) to the correct parser
 * ====================================================================== */

static int parse_value_for_id(prop_id_t id, const char *value, prop_value_t *out) {
    if (id <= PROP_UNKNOWN || id >= PROP__COUNT) return -1;
    const prop_meta_t *meta = &PROP_META[id];

    /* Custom parser takes priority (font-weight, text-align, line-height) */
    if (meta->parse) return meta->parse(value, out);

    /* Dispatch by expected value kind */
    switch (meta->kind) {
    case PVAL_STRING:
        out->kind = PVAL_STRING;
        out->u.s = TRACKED_STRDUP(value);
        return out->u.s ? 0 : -1;
    case PVAL_LENGTH:
    case PVAL_LENGTH_EM:
    case PVAL_PERCENT:
        return parse_length(value, out);
    case PVAL_COLOR:
        return parse_color(value, out);
    default:
        return -1;
    }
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
