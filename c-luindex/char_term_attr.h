#ifndef CHAR_TERM_ATTR_H
#define CHAR_TERM_ATTR_H

#include <stdint.h>
#include "lucene_chars.h"  /* portable char16_t */
#include "luindex.h"       /* for TRACKED_MALLOC etc. */

typedef struct CharTermAttribute {
    char16_t *buffer;
    int32_t   length;
    int32_t   capacity;
} CharTermAttribute;

CharTermAttribute *cta_new(void);
void               cta_free(CharTermAttribute *a);

char16_t *cta_buffer(CharTermAttribute *a);
int32_t   cta_length(const CharTermAttribute *a);
int32_t   cta_capacity(const CharTermAttribute *a);

void      cta_set_length(CharTermAttribute *a, int32_t len);
void      cta_set_empty(CharTermAttribute *a);
void      cta_copy_buffer(CharTermAttribute *a, const char16_t *src, int32_t off, int32_t len);
void      cta_resize_buffer(CharTermAttribute *a, int32_t new_size);

int32_t   cta_to_utf8(const CharTermAttribute *a, char *out, int32_t out_cap);

#endif
