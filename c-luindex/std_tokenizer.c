/*
 * std_tokenizer.c — port of Lucene 9.7.0 StandardTokenizer.java
 *
 * Wraps StdTokenizerImpl (the scanner) and exposes a TokenStream that
 * populates the four shared attributes (term, offset, type, posinc).
 */

#include "std_tokenizer.h"
#include "std_tokenizer_impl.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include "lucene_chars.h"
#include "luindex.h"
#include <string.h>
#include <stdlib.h>

/* Copied from StandardTokenizer.TOKEN_TYPES (lines 60-70). Array index ==
   the integer constant returned by sti_get_next_token (STI_ALPHANUM, etc.)
   since both StandardTokenizer.{ALPHANUM,NUM,...} and our STI_* enum use
   the same 0..7 numbering. */
static const char *TOKEN_TYPES[] = {
    "<ALPHANUM>",
    "<NUM>",
    "<SOUTHEAST_ASIAN>",
    "<IDEOGRAPHIC>",
    "<HIRAGANA>",
    "<KATAKANA>",
    "<HANGUL>",
    "<EMOJI>",
};

struct StandardTokenizer {
    TokenStream base;
    StdTokenizerImpl *scanner;
    int32_t max_token_length;     /* default 255 */
    int32_t skipped_positions;

    /* Owned UTF-16 copy of the current document. */
    char16_t *input_utf16;
    int32_t   input_utf16_len;
    int32_t   input_utf16_cap;
};

static bool st_increment(TokenStream *ts) {
    StandardTokenizer *t = (StandardTokenizer *)ts;

    /* clearAttributes() equivalent: reset term length. Other attributes
       are unconditionally overwritten below. */
    cta_set_empty(ts->term_attr);
    t->skipped_positions = 0;

    for (;;) {
        int tok = sti_get_next_token(t->scanner);
        if (tok == STI_YYEOF) return false;

        int32_t len = sti_yylength(t->scanner);
        if (len <= t->max_token_length) {
            pia_set(ts->posinc_attr, t->skipped_positions + 1);
            /* scanner.getText(termAtt) in Java — copies the current match
               into the term attribute's buffer. */
            cta_resize_buffer(ts->term_attr, len);
            int32_t n = sti_copy_token(t->scanner, cta_buffer(ts->term_attr), len);
            cta_set_length(ts->term_attr, n);

            int32_t start = sti_yychar(t->scanner);
            oa_set_offset(ts->offset_attr, start, start + n);
            ta_set_type(ts->type_attr, TOKEN_TYPES[tok]);
            return true;
        } else {
            t->skipped_positions++;
        }
    }
}

static void st_reset(TokenStream *ts) {
    StandardTokenizer *t = (StandardTokenizer *)ts;
    sti_set_reader(t->scanner, t->input_utf16, t->input_utf16_len);
    t->skipped_positions = 0;
}

static void st_end(TokenStream *ts) {
    StandardTokenizer *t = (StandardTokenizer *)ts;
    /* Final offset == end of input (in UTF-16 units). */
    oa_set_offset(ts->offset_attr, t->input_utf16_len, t->input_utf16_len);
    pia_set(ts->posinc_attr, pia_get(ts->posinc_attr) + t->skipped_positions);
}

static void st_close(TokenStream *ts) {
    StandardTokenizer *t = (StandardTokenizer *)ts;
    TRACKED_FREE(t->input_utf16);
    sti_free(t->scanner);
    ts_deinit(ts);
    TRACKED_FREE(t);
}

StandardTokenizer *standard_tokenizer_new(void) {
    StandardTokenizer *t = TRACKED_MALLOC(sizeof *t);
    memset(t, 0, sizeof *t);
    ts_init(&t->base);
    t->base.increment_token = st_increment;
    t->base.reset = st_reset;
    t->base.end = st_end;
    t->base.close = st_close;
    t->scanner = sti_new();
    t->max_token_length = 255;   /* StandardAnalyzer.DEFAULT_MAX_TOKEN_LENGTH */
    return t;
}

void standard_tokenizer_set_utf8(StandardTokenizer *t,
                                 const char *utf8, int32_t utf8_len) {
    int32_t need = utf8_len + 1;
    if (t->input_utf16_cap < need) {
        t->input_utf16 = TRACKED_REALLOC(t->input_utf16,
                                         (size_t)need * sizeof(char16_t));
        t->input_utf16_cap = need;
    }
    t->input_utf16_len = lc_utf8_to_utf16(utf8, utf8_len,
                                          t->input_utf16, t->input_utf16_cap);
}

TokenStream *standard_tokenizer_as_token_stream(StandardTokenizer *t) {
    return &t->base;
}

void standard_tokenizer_set_max_token_length(StandardTokenizer *t, int32_t n) {
    t->max_token_length = n;
}
