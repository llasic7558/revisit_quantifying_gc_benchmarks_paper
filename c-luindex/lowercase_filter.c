/*
 * lowercase_filter.c — port of Lucene 9.7.0 LowerCaseFilter.java
 *
 * Java: `CharacterUtils.toLowerCase(termAtt.buffer(), 0, termAtt.length())`
 * iterates code points, applies Character.toLowerCase per codepoint, writes
 * back as UTF-16. We use ICU u_tolower for the per-codepoint mapping.
 */

#include "lowercase_filter.h"
#include "char_term_attr.h"
#include "lucene_chars.h"
#include "luindex.h"
#include <unicode/uchar.h>
#include <stdbool.h>

struct LowerCaseFilter {
    TokenStream base;
    TokenStream *input;    /* upstream; we don't own its attributes */
};

/* Port of CharacterUtils.toLowerCase(char[], int, int). */
static void to_lower_case(char16_t *buf, int32_t off, int32_t limit) {
    for (int32_t i = off; i < limit; ) {
        int32_t cp = lc_codepoint_at(buf, i, limit);
        int32_t lc = (int32_t)u_tolower((UChar32)cp);
        i += lc_code_point_to_chars(lc, buf, i);
    }
}

static bool lcf_increment(TokenStream *ts) {
    LowerCaseFilter *f = (LowerCaseFilter *)ts;
    if (!f->input->increment_token(f->input)) return false;
    to_lower_case(cta_buffer(ts->term_attr), 0, cta_length(ts->term_attr));
    return true;
}

static void lcf_reset(TokenStream *ts) {
    LowerCaseFilter *f = (LowerCaseFilter *)ts;
    f->input->reset(f->input);
}

static void lcf_end(TokenStream *ts) {
    LowerCaseFilter *f = (LowerCaseFilter *)ts;
    f->input->end(f->input);
}

static void lcf_close(TokenStream *ts) {
    LowerCaseFilter *f = (LowerCaseFilter *)ts;
    f->input->close(f->input);
    /* Filter does NOT own attributes — they belong to upstream. */
    TRACKED_FREE(f);
}

LowerCaseFilter *lowercase_filter_new(TokenStream *upstream) {
    LowerCaseFilter *f = TRACKED_MALLOC(sizeof *f);
    f->base.increment_token = lcf_increment;
    f->base.reset = lcf_reset;
    f->base.end = lcf_end;
    f->base.close = lcf_close;
    /* Share upstream's attribute pointers. */
    f->base.term_attr   = upstream->term_attr;
    f->base.offset_attr = upstream->offset_attr;
    f->base.type_attr   = upstream->type_attr;
    f->base.posinc_attr = upstream->posinc_attr;
    f->base.owns_attrs  = false;
    f->input = upstream;
    return f;
}

TokenStream *lowercase_filter_as_token_stream(LowerCaseFilter *f) {
    return &f->base;
}
