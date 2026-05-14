/* Stub TokenStream emits two tokens ("hi", "there") then EOS.
   Verifies vtable dispatch and attribute sharing. */
#include "token_stream.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

typedef struct StubTokenizer {
    TokenStream base;
    int step;
} StubTokenizer;

static bool stub_increment(TokenStream *ts) {
    StubTokenizer *s = (StubTokenizer *)ts;
    cta_set_empty(ts->term_attr);
    if (s->step == 0) {
        char16_t buf[] = { 'h', 'i' };
        cta_copy_buffer(ts->term_attr, buf, 0, 2);
        oa_set_offset(ts->offset_attr, 0, 2);
        s->step++;
        return true;
    } else if (s->step == 1) {
        char16_t buf[] = { 't', 'h', 'e', 'r', 'e' };
        cta_copy_buffer(ts->term_attr, buf, 0, 5);
        oa_set_offset(ts->offset_attr, 3, 8);
        s->step++;
        return true;
    }
    return false;
}
static void stub_reset(TokenStream *ts) { ((StubTokenizer *)ts)->step = 0; }
static void stub_end(TokenStream *ts)   { (void)ts; }
static void stub_close(TokenStream *ts) { (void)ts; }

int main(void) {
    StubTokenizer s;
    ts_init(&s.base);
    s.base.increment_token = stub_increment;
    s.base.reset = stub_reset;
    s.base.end = stub_end;
    s.base.close = stub_close;
    s.step = 0;

    s.base.reset(&s.base);
    assert(s.base.increment_token(&s.base));
    assert(cta_length(s.base.term_attr) == 2);
    assert(s.base.increment_token(&s.base));
    assert(cta_length(s.base.term_attr) == 5);
    assert(!s.base.increment_token(&s.base));

    ts_deinit(&s.base);
    printf("test_token_stream: PASS\n");
    return 0;
}
