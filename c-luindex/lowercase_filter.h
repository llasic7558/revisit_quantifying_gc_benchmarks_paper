#ifndef LOWERCASE_FILTER_H
#define LOWERCASE_FILTER_H

#include "token_stream.h"

typedef struct LowerCaseFilter LowerCaseFilter;

LowerCaseFilter *lowercase_filter_new(TokenStream *upstream);
TokenStream     *lowercase_filter_as_token_stream(LowerCaseFilter *f);

#endif
