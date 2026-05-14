#include "char_term_attr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_init(void) {
    CharTermAttribute *a = cta_new();
    assert(a != NULL);
    assert(cta_length(a) == 0);
    assert(cta_buffer(a) != NULL);
    assert(cta_capacity(a) >= 10);
    cta_free(a);
}

static void test_copy_buffer(void) {
    CharTermAttribute *a = cta_new();
    char16_t src[] = { 'h', 'i', 0x00E9 };   /* "hié" */
    cta_copy_buffer(a, src, 0, 3);
    assert(cta_length(a) == 3);
    assert(cta_buffer(a)[0] == 'h');
    assert(cta_buffer(a)[2] == 0x00E9);
    cta_free(a);
}

static void test_grow(void) {
    CharTermAttribute *a = cta_new();
    int32_t prev = cta_capacity(a);
    cta_resize_buffer(a, 1000);
    assert(cta_capacity(a) >= 1000);
    assert(cta_capacity(a) > prev);
    assert((cta_capacity(a) & 3) == 0);  /* 4-byte aligned per ArrayUtil.oversize */
    cta_free(a);
}

static void test_set_empty(void) {
    CharTermAttribute *a = cta_new();
    char16_t src[] = { 'x' };
    cta_copy_buffer(a, src, 0, 1);
    cta_set_empty(a);
    assert(cta_length(a) == 0);
    cta_free(a);
}

static void test_utf8_out(void) {
    CharTermAttribute *a = cta_new();
    char16_t src[] = { 0xD83D, 0xDE00 };  /* U+1F600 */
    cta_copy_buffer(a, src, 0, 2);
    char out[8];
    int32_t n = cta_to_utf8(a, out, sizeof out);
    assert(n == 4);
    assert((uint8_t)out[0] == 0xF0);
    cta_free(a);
}

int main(void) {
    test_init();
    test_copy_buffer();
    test_grow();
    test_set_empty();
    test_utf8_out();
    printf("test_char_term_attr: PASS\n");
    return 0;
}
