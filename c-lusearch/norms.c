#include "lusearch.h"
#include <stdint.h>

/*
 * SmallFloat encoding matching Lucene's SmallFloat.intToByte4() / byte4ToInt().
 *
 * Lucene's scheme: 4 significant bits (3 explicit mantissa + 1 implicit leading bit),
 * similar to IEEE float. Values 0-23 (NUM_FREE_VALUES) stored exactly.
 * Values 24+ encoded as: longToInt4(value - 24) + 24.
 *
 * longToInt4: subnormal (0-7) stored directly. Normal: ((shift+1) << 3) | mantissa.
 */

#define NUM_FREE_VALUES 24

float LENGTH_TABLE[256];

/* Core encoding: 4 significant bits (3 explicit + 1 implicit leading) */
static int long_to_int4(int64_t value) {
    if (value < 8) return (int)value;  /* subnormal: direct */
    /* Find highest set bit position */
    int bits = 63 - __builtin_clzll((unsigned long long)value);
    int shift = bits - 3;
    int mantissa = (int)((value >> shift) & 0x7);  /* 3 explicit bits, leading 1 stripped */
    return ((shift + 1) << 3) | mantissa;
}

/* Core decoding */
static int64_t int4_to_long(int encoded) {
    if (encoded < 8) return (int64_t)encoded;  /* subnormal */
    int shift_field = encoded >> 3;
    int mantissa = encoded & 7;
    int shift = shift_field - 1;
    return (int64_t)(mantissa | 8) << shift;  /* restore implicit leading 1 */
}

uint8_t encode_norm(int32_t doc_length) {
    if (doc_length < NUM_FREE_VALUES) return (uint8_t)doc_length;
    int encoded = NUM_FREE_VALUES + long_to_int4((int64_t)(doc_length - NUM_FREE_VALUES));
    return (uint8_t)(encoded < 255 ? encoded : 255);
}

int32_t decode_norm(uint8_t encoded) {
    if (encoded < NUM_FREE_VALUES) return (int32_t)encoded;
    return (int32_t)int4_to_long(encoded - NUM_FREE_VALUES) + NUM_FREE_VALUES;
}

void init_length_table(void) {
    for (int i = 0; i < 256; i++) {
        LENGTH_TABLE[i] = (float)decode_norm((uint8_t)i);
    }
}
