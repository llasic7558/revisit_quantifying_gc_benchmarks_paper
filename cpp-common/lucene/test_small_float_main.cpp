#include "SmallFloat.hpp"
#include <climits>
#include <cstdint>
#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); failures++; }} while (0)
#define CHECK_EQ(a, b) do { if ((a) != (b)) { \
    std::fprintf(stderr, "FAIL line %d: %s != %s (%ld vs %ld)\n", __LINE__, #a, #b, \
                 static_cast<long>(a), static_cast<long>(b)); failures++; }} while (0)

int main() {
    using namespace lucene::SmallFloat;

    // Subnormal range: 0..23 stored directly.
    for (int i = 0; i < 24; i++) {
        CHECK_EQ(intToByte4(i), static_cast<uint8_t>(i));
        CHECK_EQ(byte4ToInt(static_cast<uint8_t>(i)), i);
    }

    // First non-subnormal: byte=24 ↔ int=24.
    CHECK_EQ(intToByte4(24), 24);
    CHECK_EQ(byte4ToInt(24), 24);

    // Int4 subnormal portion (encoded 24..31 map to values 24..31 one-to-one).
    for (int i = 24; i < 32; i++) {
        CHECK_EQ(intToByte4(i), static_cast<uint8_t>(i));
        CHECK_EQ(byte4ToInt(static_cast<uint8_t>(i)), i);
    }

    // Int4 normal portion: byte=32 ↔ value=32 (first normal-range entry).
    //   encoded=8 (byte=32): shift_field=1, mantissa=0, shift=0, value=(0|8)<<0 = 8 -> +24 = 32
    CHECK_EQ(byte4ToInt(32), 32);

    // Quantization kicks in where adjacent bytes map to non-adjacent decoded values.
    //   byte=40 -> int4 encoded=16: shift_field=2, mantissa=0, shift=1, value=(0|8)<<1=16 -> +24=40
    //   byte=41 -> int4 encoded=17: shift_field=2, mantissa=1, shift=1, value=(1|8)<<1=18 -> +24=42
    //   byte=42 -> int4 encoded=18: shift_field=2, mantissa=2, shift=1, value=(2|8)<<1=20 -> +24=44
    CHECK_EQ(byte4ToInt(40), 40);
    CHECK_EQ(byte4ToInt(41), 42);  // skips 41 due to quantization
    CHECK_EQ(byte4ToInt(42), 44);

    // Round-trip with quantization: encoding 41 should give the byte that
    // decodes back to the quantized value closest to (but not exceeding) 41 — which is 40.
    CHECK_EQ(intToByte4(41), 40);  // 41 quantizes down to 40 (byte=40 decodes to 40)
    CHECK_EQ(intToByte4(42), 41);  // 42 maps to byte=41 (which decodes to 42)
    CHECK_EQ(intToByte4(43), 41);  // 43 quantizes down to 42 (byte=41 decodes to 42)
    CHECK_EQ(intToByte4(44), 42);  // 44 maps to byte=42 (decodes to 44)

    // Larger values: quantization gets coarser as magnitude grows.
    // These test the upper range — exact values derivable from the algorithm.
    uint8_t enc_1000 = intToByte4(1000);
    int32_t dec_1000 = byte4ToInt(enc_1000);
    CHECK(dec_1000 >= 900 && dec_1000 <= 1000);  // within ~12.5% (4-bit mantissa)
    // Round-trip stability: encoding the decoded value gives back the same byte.
    CHECK_EQ(intToByte4(dec_1000), enc_1000);

    // Saturation: very large values cap at 255.
    CHECK_EQ(intToByte4(INT_MAX), 255);

    // Saturation round-trip stability: the decoded value of 255 must
    // re-encode to 255 (otherwise the saturation path has a bug).
    CHECK_EQ(intToByte4(byte4ToInt(255)), 255);

    if (failures) { std::fprintf(stderr, "\n%d failure(s)\n", failures); return 1; }
    std::fprintf(stderr, "OK\n");
    return 0;
}
