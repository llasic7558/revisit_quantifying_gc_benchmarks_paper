#ifndef STD_ANALYZER_H
#define STD_ANALYZER_H

#include "token_stream.h"
#include <stdint.h>

typedef struct StandardAnalyzer StandardAnalyzer;

StandardAnalyzer *std_analyzer_new(void);
void              std_analyzer_free(StandardAnalyzer *a);

/* Build a fresh tokenizer + filter chain for one document.
   Caller owns the returned TokenStream and must call its close() slot
   when done (which frees the filter, scanner, attributes, and buffer). */
TokenStream *std_analyzer_token_stream(StandardAnalyzer *a,
                                       const char *utf8, int32_t utf8_len);

#endif
