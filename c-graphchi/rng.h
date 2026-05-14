#ifndef CGRAPHCHI_RNG_H
#define CGRAPHCHI_RNG_H

#include <stdint.h>

typedef struct { uint64_t state; } JavaRandom;

void     rng_seed(JavaRandom *r, int64_t seed);
uint32_t rng_next_bits(JavaRandom *r, int bits);  /* bits in [1, 32] */
int32_t  rng_next_int(JavaRandom *r);
double   rng_next_double(JavaRandom *r);

#endif
