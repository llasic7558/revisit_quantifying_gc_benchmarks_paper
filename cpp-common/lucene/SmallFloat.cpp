#include "SmallFloat.hpp"

namespace lucene {
namespace SmallFloat {

namespace {

constexpr int NUM_FREE_VALUES = 24;

// Encode a 63-bit-range non-negative integer into 8 bits.
// Subnormals: values < 8 stored as-is.
// Normals: ((shift+1) << 3) | mantissa, where mantissa = 3 explicit bits
// after the leading 1-bit, and shift is how far that leading 1 is.
int long_to_int4(int64_t value) {
    if (value < 8) return static_cast<int>(value);
    // Highest set bit position (0-indexed).
    int bits = 0;
    {
        uint64_t v = static_cast<uint64_t>(value);
        while ((v >> (bits + 1)) != 0) bits++;
    }
    int shift = bits - 3;
    int mantissa = static_cast<int>((value >> shift) & 0x7);
    return ((shift + 1) << 3) | mantissa;
}

// Inverse of long_to_int4.
int64_t int4_to_long(int encoded) {
    if (encoded < 8) return static_cast<int64_t>(encoded);
    int shift_field = encoded >> 3;
    int mantissa = encoded & 7;
    int shift = shift_field - 1;
    return static_cast<int64_t>(mantissa | 8) << shift;
}

}  // namespace

uint8_t intToByte4(int32_t i) {
    if (i < NUM_FREE_VALUES) return static_cast<uint8_t>(i);
    int encoded = NUM_FREE_VALUES +
                  long_to_int4(static_cast<int64_t>(i - NUM_FREE_VALUES));
    return static_cast<uint8_t>(encoded < 255 ? encoded : 255);
}

int32_t byte4ToInt(uint8_t b) {
    int encoded = static_cast<int>(b);
    if (encoded < NUM_FREE_VALUES) return encoded;
    return static_cast<int32_t>(int4_to_long(encoded - NUM_FREE_VALUES)) + NUM_FREE_VALUES;
}

}  // namespace SmallFloat
}  // namespace lucene
