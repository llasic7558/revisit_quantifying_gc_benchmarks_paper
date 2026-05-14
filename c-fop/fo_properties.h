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
