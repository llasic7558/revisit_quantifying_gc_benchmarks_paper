#include "luindex.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static int tests_run = 0;
static int tests_passed = 0;

#define ASSERT(msg, cond) do { \
    tests_run++; \
    if (!(cond)) { fprintf(stderr, "FAIL: %s (got %d)\n", msg, (int)(cond)); } \
    else { tests_passed++; } \
} while(0)

#define ASSERT_EQ(msg, actual, expected) do { \
    tests_run++; \
    if ((actual) != (expected)) { fprintf(stderr, "FAIL: %s: expected %d, got %d\n", msg, (int)(expected), (int)(actual)); } \
    else { tests_passed++; } \
} while(0)

int main(void) {
    /* Exact values from Lucene 9.7 SmallFloat.intToByte4() */
    ASSERT_EQ("encode(0)", encode_norm(0), 0);
    ASSERT_EQ("encode(1)", encode_norm(1), 1);
    ASSERT_EQ("encode(23)", encode_norm(23), 23);
    ASSERT_EQ("encode(24)", encode_norm(24), 24);
    ASSERT_EQ("encode(25)", encode_norm(25), 25);
    ASSERT_EQ("encode(39)", encode_norm(39), 39);
    ASSERT_EQ("encode(40)", encode_norm(40), 40);
    ASSERT_EQ("encode(41)", encode_norm(41), 40);  /* pairs collapse */
    ASSERT_EQ("encode(42)", encode_norm(42), 41);
    ASSERT_EQ("encode(50)", encode_norm(50), 45);
    ASSERT_EQ("encode(100)", encode_norm(100), 57);
    ASSERT_EQ("encode(200)", encode_norm(200), 67);
    ASSERT_EQ("encode(500)", encode_norm(500), 78);
    ASSERT_EQ("encode(1000)", encode_norm(1000), 87);
    ASSERT_EQ("encode(5000)", encode_norm(5000), 105);
    ASSERT_EQ("encode(10000)", encode_norm(10000), 113);
    ASSERT_EQ("encode(16353)", encode_norm(16353), 119);

    /* Decode table from Lucene 9.7 SmallFloat.byte4ToInt() */
    init_length_table();
    ASSERT_EQ("decode(0)", (int)LENGTH_TABLE[0], 0);
    ASSERT_EQ("decode(1)", (int)LENGTH_TABLE[1], 1);
    ASSERT_EQ("decode(23)", (int)LENGTH_TABLE[23], 23);
    ASSERT_EQ("decode(24)", (int)LENGTH_TABLE[24], 24);
    ASSERT_EQ("decode(39)", (int)LENGTH_TABLE[39], 39);
    ASSERT_EQ("decode(40)", (int)LENGTH_TABLE[40], 40);
    ASSERT_EQ("decode(41)", (int)LENGTH_TABLE[41], 42);
    ASSERT_EQ("decode(42)", (int)LENGTH_TABLE[42], 44);
    ASSERT_EQ("decode(48)", (int)LENGTH_TABLE[48], 56);
    ASSERT_EQ("decode(49)", (int)LENGTH_TABLE[49], 60);

    /* Monotonicity */
    int mono_pass = 0, mono_total = 0;
    for (int i = 1; i < 100000; i += 137) {
        uint8_t a = encode_norm(i);
        uint8_t b = encode_norm(i + 1);
        mono_total++;
        if (b >= a) mono_pass++;
        else fprintf(stderr, "FAIL: encode monotonicity at %d\n", i);
    }
    tests_run += mono_total;
    tests_passed += mono_pass;

    int lt_pass = 0, lt_total = 0;
    for (int i = 1; i < 256; i++) {
        lt_total++;
        if (LENGTH_TABLE[i] >= LENGTH_TABLE[i-1]) lt_pass++;
        else fprintf(stderr, "FAIL: LENGTH_TABLE[%d]=%.0f < [%d]=%.0f\n",
                     i, LENGTH_TABLE[i], i-1, LENGTH_TABLE[i-1]);
    }
    tests_run += lt_total;
    tests_passed += lt_pass;

    printf("norms: %d/%d tests passed\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}
