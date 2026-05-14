#include "lucene_chars.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

static void test_ascii_roundtrip(void) {
    const char *s = "Hello, World!";
    char16_t u16[64];
    int32_t n = lc_utf8_to_utf16(s, (int32_t)strlen(s), u16, 64);
    assert(n == 13);
    char back[64];
    int32_t m = lc_utf16_to_utf8(u16, n, back, sizeof back);
    assert(m == 13);
    back[m] = 0;
    assert(strcmp(back, s) == 0);
}

static void test_bmp_roundtrip(void) {
    /* "café" — 'é' is U+00E9, 2 UTF-8 bytes, 1 UTF-16 code unit */
    const char *s = "caf\xc3\xa9";
    char16_t u16[16];
    int32_t n = lc_utf8_to_utf16(s, 5, u16, 16);
    assert(n == 4);
    assert(u16[3] == 0x00E9);
}

static void test_supplementary_roundtrip(void) {
    /* U+1F600 (grinning face) — 4 UTF-8 bytes, 2 UTF-16 code units (surrogate pair) */
    const char *s = "\xf0\x9f\x98\x80";
    char16_t u16[4];
    int32_t n = lc_utf8_to_utf16(s, 4, u16, 4);
    assert(n == 2);
    assert(u16[0] == 0xD83D);
    assert(u16[1] == 0xDE00);
}

int main(void) {
    test_ascii_roundtrip();
    test_bmp_roundtrip();
    test_supplementary_roundtrip();
    printf("test_lucene_chars: PASS\n");
    return 0;
}
