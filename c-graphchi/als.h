#ifndef CGRAPHCHI_ALS_H
#define CGRAPHCHI_ALS_H

#include <stdint.h>
#include <stddef.h>
#include <stdatomic.h>

#define ALS_D       20
#define ALS_LAMBDA  0.065
#define ALS_NITERS  5

typedef struct {
    int32_t  num_edges;
    int32_t  capacity;
    int32_t *neighbor;
    float   *weight;
    int32_t  vertex_id;
} ChiVertex;

typedef struct {
    int32_t   NL, NR, N;
    double   *factors;
    int       cur_iter;
    int       is_last_iter;
    _Atomic uint64_t rmse_sq_bits;
    _Atomic uint64_t edges_seen;
    _Atomic uint64_t npd_count;
} AlsCtx;

void   als_init_factors(AlsCtx *ctx, int32_t NL, int32_t NR, int64_t seed);
void   als_free(AlsCtx *ctx);

void   als_atomic_add_double(_Atomic uint64_t *target, double v);
double als_atomic_load_double(const _Atomic uint64_t *target);

void   als_update(const ChiVertex *v, AlsCtx *ctx);

#endif
