#include "char_term_attr.h"
#include "lucene_chars.h"
#include <string.h>

#define MIN_BUFFER_SIZE 10  /* matches CharTermAttributeImpl */

/* Java ArrayUtil.oversize(minTargetSize, bytesPerElement=2):
 *   extra = max(minTargetSize/8, 3)
 *   newSize = minTargetSize + extra
 *   round up to multiple of 4 bytes / 2 chars
 */
static int32_t oversize_chars(int32_t min_size) {
    if (min_size < 0) min_size = 0;
    int32_t extra = min_size >> 3;
    if (extra < 3) extra = 3;
    int32_t new_size = min_size + extra;
    return (new_size + 3) & ~3;
}

CharTermAttribute *cta_new(void) {
    CharTermAttribute *a = TRACKED_MALLOC(sizeof *a);
    a->capacity = MIN_BUFFER_SIZE;
    a->length = 0;
    a->buffer = TRACKED_MALLOC((size_t)a->capacity * sizeof(char16_t));
    return a;
}

void cta_free(CharTermAttribute *a) {
    if (!a) return;
    TRACKED_FREE(a->buffer);
    TRACKED_FREE(a);
}

char16_t *cta_buffer(CharTermAttribute *a) { return a->buffer; }
int32_t   cta_length(const CharTermAttribute *a) { return a->length; }
int32_t   cta_capacity(const CharTermAttribute *a) { return a->capacity; }

void cta_set_length(CharTermAttribute *a, int32_t len) { a->length = len; }
void cta_set_empty(CharTermAttribute *a) { a->length = 0; }

void cta_resize_buffer(CharTermAttribute *a, int32_t new_size) {
    if (a->capacity >= new_size) return;
    int32_t target = oversize_chars(new_size);
    a->buffer = TRACKED_REALLOC(a->buffer, (size_t)target * sizeof(char16_t));
    a->capacity = target;
}

void cta_copy_buffer(CharTermAttribute *a, const char16_t *src, int32_t off, int32_t len) {
    cta_resize_buffer(a, len);
    memcpy(a->buffer, src + off, (size_t)len * sizeof(char16_t));
    a->length = len;
}

int32_t cta_to_utf8(const CharTermAttribute *a, char *out, int32_t out_cap) {
    return lc_utf16_to_utf8(a->buffer, a->length, out, out_cap);
}
