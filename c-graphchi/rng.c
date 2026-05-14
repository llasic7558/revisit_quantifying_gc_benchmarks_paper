#include "rng.h"

#define LCG_MULT  0x5DEECE66DULL
#define LCG_ADD   0xBULL
#define LCG_MASK  ((1ULL << 48) - 1)

void rng_seed(JavaRandom *r, int64_t seed) {
    r->state = ((uint64_t)seed ^ LCG_MULT) & LCG_MASK;
}

uint32_t rng_next_bits(JavaRandom *r, int bits) {
    r->state = (r->state * LCG_MULT + LCG_ADD) & LCG_MASK;
    return (uint32_t)(r->state >> (48 - bits));
}

int32_t rng_next_int(JavaRandom *r) {
    return (int32_t)rng_next_bits(r, 32);
}

double rng_next_double(JavaRandom *r) {
    uint64_t hi = (uint64_t)rng_next_bits(r, 26) << 27;
    uint64_t lo = (uint64_t)rng_next_bits(r, 27);
    return (double)(hi | lo) / (double)(1ULL << 53);
}
