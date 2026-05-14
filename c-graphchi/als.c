#include "als.h"
#include "rng.h"
#include "alloc_track.h"
#include "cholesky.h"
#include <stdlib.h>
#include <string.h>

void als_atomic_add_double(_Atomic uint64_t *t, double v) {
    uint64_t cur, want;
    double curd;
    do {
        cur = atomic_load(t);
        memcpy(&curd, &cur, sizeof(double));
        double newd = curd + v;
        memcpy(&want, &newd, sizeof(double));
    } while (!atomic_compare_exchange_weak(t, &cur, want));
}

double als_atomic_load_double(const _Atomic uint64_t *t) {
    uint64_t bits = atomic_load(t);
    double d;
    memcpy(&d, &bits, sizeof(double));
    return d;
}

void als_init_factors(AlsCtx *ctx, int32_t NL, int32_t NR, int64_t seed) {
    memset(ctx, 0, sizeof(*ctx));
    ctx->NL = NL; ctx->NR = NR;
    ctx->N  = NL + NR;
    /* Untracked allocation: factor matrix lives outside the timed region. */
    ctx->factors = malloc((size_t)ctx->N * ALS_D * sizeof(double));
    JavaRandom r;
    rng_seed(&r, seed);
    for (int32_t v = 0; v < ctx->N; v++)
        for (int d = 0; d < ALS_D; d++)
            ctx->factors[(size_t)v * ALS_D + d] = rng_next_double(&r);
    uint64_t zero = 0;
    atomic_store(&ctx->rmse_sq_bits, zero);
    atomic_store(&ctx->edges_seen, 0);
    atomic_store(&ctx->npd_count, 0);
}

void als_free(AlsCtx *ctx) {
    free(ctx->factors);
    memset(ctx, 0, sizeof(*ctx));
}

static double als_dot(const double *a, const double *b, int n) {
    double s = 0;
    for (int i = 0; i < n; i++) s += a[i] * b[i];
    return s;
}

void als_update(const ChiVertex *v, AlsCtx *ctx) {
    int e_count = v->num_edges;
    if (e_count == 0) return;

    double *XtX = TRACKED_MALLOC(ALS_D * ALS_D * sizeof(double));
    double *Xty = TRACKED_MALLOC(ALS_D * sizeof(double));
    memset(XtX, 0, ALS_D * ALS_D * sizeof(double));
    memset(Xty, 0, ALS_D * sizeof(double));

    for (int e = 0; e < e_count; e++) {
        const double *neigh = &ctx->factors[(size_t)v->neighbor[e] * ALS_D];
        float rating = v->weight[e];
        for (int i = 0; i < ALS_D; i++) {
            double ni = neigh[i];
            for (int j = 0; j < ALS_D; j++)
                XtX[i*ALS_D + j] += ni * neigh[j];
            Xty[i] += rating * ni;
        }
    }

    double reg = ALS_LAMBDA * (double)e_count;
    for (int i = 0; i < ALS_D; i++) XtX[i*ALS_D + i] += reg;

    if (cholesky_decompose(XtX, ALS_D) == 0) {
        cholesky_solve(XtX, Xty, ALS_D);
        memcpy(&ctx->factors[(size_t)v->vertex_id * ALS_D], Xty, ALS_D * sizeof(double));
    } else {
        atomic_fetch_add(&ctx->npd_count, 1);
    }

    if (ctx->is_last_iter) {
        const double *uf = &ctx->factors[(size_t)v->vertex_id * ALS_D];
        for (int e = 0; e < e_count; e++) {
            const double *nf = &ctx->factors[(size_t)v->neighbor[e] * ALS_D];
            double pred = als_dot(uf, nf, ALS_D);
            double err = pred - (double)v->weight[e];
            als_atomic_add_double(&ctx->rmse_sq_bits, err * err);
            atomic_fetch_add(&ctx->edges_seen, 1);
        }
    }

    TRACKED_FREE(XtX);
    TRACKED_FREE(Xty);
}
