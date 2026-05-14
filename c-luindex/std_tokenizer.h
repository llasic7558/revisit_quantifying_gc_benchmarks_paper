#ifndef STD_TOKENIZER_H
#define STD_TOKENIZER_H

#include "token_stream.h"
#include <stdint.h>

typedef struct StandardTokenizer StandardTokenizer;

StandardTokenizer *standard_tokenizer_new(void);

/* Supply the document as UTF-8; internally converted once to UTF-16. */
void standard_tokenizer_set_utf8(StandardTokenizer *t,
                                 const char *utf8, int32_t utf8_len);

/* Access the TokenStream base for passing to a downstream filter. */
TokenStream *standard_tokenizer_as_token_stream(StandardTokenizer *t);

/* Optional: override the default 255-char max token length. */
void standard_tokenizer_set_max_token_length(StandardTokenizer *t, int32_t n);

#endif
