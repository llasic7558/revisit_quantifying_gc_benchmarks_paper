#ifndef CFOP_FONTS_AFM_H
#define CFOP_FONTS_AFM_H

#include "fop.h"

typedef struct {
    int32_t codepoint;
    int32_t width;       /* in 1/1000 em (matches AFM convention) */
} font_glyph_t;

typedef struct font {
    char    *family;
    char    *full_name;
    bool     bold, italic;
    int32_t  units_per_em;     /* almost always 1000 for AFM */
    int32_t  ascender, descender, cap_height, x_height;
    int32_t  bbox[4];          /* llx lly urx ury */

    font_glyph_t *glyphs;
    size_t        n_glyphs;
    size_t        cap_glyphs;
} font_t;

typedef struct font_registry {
    font_t **fonts;
    size_t   n_fonts;
    size_t   cap_fonts;
} font_registry_t;

font_registry_t *font_registry_new(void);
void             font_registry_free(font_registry_t *r);

/* Load every *.afm file from `dir`, registering them under their family/style. */
fop_status_t font_registry_load_dir(font_registry_t *r, const char *dir, error_context_t *ec);

/* Lookup by family name + bold/italic flags. Falls back to Helvetica if family
 * is unknown; if no fonts at all are loaded, returns NULL. */
font_t *font_lookup(const font_registry_t *r, const char *family, bool bold, bool italic);

/* Width of one glyph in font units (1/units_per_em). Returns 500 for missing
 * glyphs (a sane default). */
int32_t font_char_width(const font_t *f, uint32_t codepoint);

/* Parse a single .afm file. Caller owns the returned font_t. */
fop_status_t afm_parse_file(const char *path, font_t **out, error_context_t *ec);

void font_free(font_t *f);

#endif /* CFOP_FONTS_AFM_H */
