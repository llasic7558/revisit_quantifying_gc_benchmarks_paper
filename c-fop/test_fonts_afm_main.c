/* test_fonts_afm_main.c — unit tests for fonts_afm. */

#include "fonts_afm.h"
#include "fop.h"
#include <stdio.h>
#include <string.h>

static int g_fail = 0, g_total = 0;

#define EXPECT_EQ_INT(a, b, msg) do { \
    g_total++; long _a=(long)(a), _b=(long)(b); \
    if (_a != _b) { fprintf(stderr, "  FAIL: %s: got %ld, expected %ld\n", (msg), _a, _b); g_fail++; } \
} while (0)

#define EXPECT_NOT_NULL(p, msg) do { \
    g_total++; if (!(p)) { fprintf(stderr, "  FAIL: %s: NULL\n", (msg)); g_fail++; } \
} while (0)

#define EXPECT_GT(a, b, msg) do { \
    g_total++; long _a=(long)(a), _b=(long)(b); \
    if (_a <= _b) { fprintf(stderr, "  FAIL: %s: %ld not > %ld\n", (msg), _a, _b); g_fail++; } \
} while (0)

static void test_load_dir(void) {
    fprintf(stderr, "test_load_dir\n");
    error_context_t ec; fop_error_init(&ec);
    font_registry_t *r = font_registry_new();
    fop_status_t st = font_registry_load_dir(r, "fonts", &ec);
    EXPECT_EQ_INT(st, FOP_OK, "load status");
    EXPECT_GT(r->n_fonts, 0, "fonts loaded");
    font_registry_free(r);
}

static void test_helvetica_lookup(void) {
    fprintf(stderr, "test_helvetica_lookup\n");
    error_context_t ec; fop_error_init(&ec);
    font_registry_t *r = font_registry_new();
    font_registry_load_dir(r, "fonts", &ec);
    font_t *helv = font_lookup(r, "Helvetica", false, false);
    EXPECT_NOT_NULL(helv, "Helvetica found");
    if (helv) {
        EXPECT_GT(helv->n_glyphs, 90, "glyph count");
        /* Exact widths from canonical Adobe Helvetica.afm — catches parser
         * bugs that drop or misalign WX fields. */
        EXPECT_EQ_INT(font_char_width(helv, 'A'),  667, "Helvetica A width");
        EXPECT_EQ_INT(font_char_width(helv, ' '),  278, "Helvetica space width");
        EXPECT_EQ_INT(font_char_width(helv, 'M'),  833, "Helvetica M width");
        EXPECT_EQ_INT(font_char_width(helv, '0'),  556, "Helvetica 0 width");
        /* Unknown glyph falls back to 500. */
        EXPECT_EQ_INT(font_char_width(helv, 0xFFFD), 500, "missing-glyph default");
    }
    font_registry_free(r);
}

static void test_helvetica_bold(void) {
    fprintf(stderr, "test_helvetica_bold\n");
    error_context_t ec; fop_error_init(&ec);
    font_registry_t *r = font_registry_new();
    font_registry_load_dir(r, "fonts", &ec);
    font_t *helv_bold = font_lookup(r, "Helvetica", true, false);
    EXPECT_NOT_NULL(helv_bold, "Helvetica-Bold found");
    if (helv_bold) {
        /* Bold A is generally wider than regular A. */
        font_t *helv = font_lookup(r, "Helvetica", false, false);
        if (helv) {
            int32_t bw = font_char_width(helv_bold, 'A');
            int32_t rw = font_char_width(helv, 'A');
            EXPECT_GT(bw, rw - 1, "bold not narrower than regular");
        }
    }
    font_registry_free(r);
}

int main(void) {
    test_load_dir();
    test_helvetica_lookup();
    test_helvetica_bold();
    fprintf(stderr, "\n%d/%d tests passed\n", g_total - g_fail, g_total);
    return g_fail == 0 ? 0 : 1;
}
