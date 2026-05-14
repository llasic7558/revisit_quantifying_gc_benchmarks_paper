#include "token_stream.h"
#include "char_term_attr.h"
#include "offset_attr.h"
#include "type_attr.h"
#include "posinc_attr.h"
#include <stddef.h>

void ts_init(TokenStream *ts) {
    ts->increment_token = NULL;
    ts->reset = NULL;
    ts->end = NULL;
    ts->close = NULL;
    ts->term_attr   = cta_new();
    ts->offset_attr = oa_new();
    ts->type_attr   = ta_new();
    ts->posinc_attr = pia_new();
    ts->owns_attrs  = true;
}

void ts_deinit(TokenStream *ts) {
    if (ts->owns_attrs) {
        cta_free(ts->term_attr);
        oa_free(ts->offset_attr);
        ta_free(ts->type_attr);
        pia_free(ts->posinc_attr);
    }
    ts->term_attr = NULL;
    ts->offset_attr = NULL;
    ts->type_attr = NULL;
    ts->posinc_attr = NULL;
}
