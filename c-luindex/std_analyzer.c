/*
 * std_analyzer.c — port of Lucene 9.7.0 StandardAnalyzer.java
 *
 * Java: createComponents(fieldName) returns
 *   new TokenStreamComponents(StandardTokenizer, LowerCaseFilter(StandardTokenizer)).
 *
 * Lucene 9.x StandardAnalyzer has no stop words by default (LUCENE-7444).
 */

#include "std_analyzer.h"
#include "std_tokenizer.h"
#include "lowercase_filter.h"
#include "luindex.h"

struct StandardAnalyzer {
    /* Stateless. Reserved for future maxTokenLength / stopwords tuning. */
    int _unused;
};

StandardAnalyzer *std_analyzer_new(void) {
    StandardAnalyzer *a = TRACKED_MALLOC(sizeof *a);
    a->_unused = 0;
    return a;
}

void std_analyzer_free(StandardAnalyzer *a) {
    TRACKED_FREE(a);
}

TokenStream *std_analyzer_token_stream(StandardAnalyzer *a,
                                       const char *utf8, int32_t utf8_len) {
    (void)a;
    StandardTokenizer *tok = standard_tokenizer_new();
    standard_tokenizer_set_utf8(tok, utf8, utf8_len);
    LowerCaseFilter *lcf =
        lowercase_filter_new(standard_tokenizer_as_token_stream(tok));
    return lowercase_filter_as_token_stream(lcf);
}
