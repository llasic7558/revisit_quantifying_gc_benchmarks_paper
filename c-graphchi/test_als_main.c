#include "als.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    AlsCtx ctx;
    als_init_factors(&ctx, 1, 3, 42);

    double m1[ALS_D], m2[ALS_D], m3[ALS_D];
    for (int d = 0; d < ALS_D; d++) {
        m1[d] = 0.1 * (d + 1);
        m2[d] = 0.05 * (d + 2);
        m3[d] = 0.07 * (d * 2 + 1);
        ctx.factors[(size_t)1 * ALS_D + d] = m1[d];
        ctx.factors[(size_t)2 * ALS_D + d] = m2[d];
        ctx.factors[(size_t)3 * ALS_D + d] = m3[d];
    }

    ChiVertex v;
    v.vertex_id = 0;
    v.num_edges = 3;
    v.capacity  = 3;
    int32_t neigh[3] = {1, 2, 3};
    float ratings[3] = {5.0f, 3.0f, 4.0f};
    v.neighbor = neigh;
    v.weight   = ratings;

    ctx.cur_iter = 0;
    ctx.is_last_iter = 0;
    als_update(&v, &ctx);

    /* Recompute expected via independent Gauss elimination. */
    double XtX[ALS_D*ALS_D], Xty[ALS_D];
    memset(XtX, 0, sizeof(XtX));
    memset(Xty, 0, sizeof(Xty));
    const double *all[3] = {m1, m2, m3};
    float rs[3] = {5.0f, 3.0f, 4.0f};
    for (int e = 0; e < 3; e++) {
        for (int i = 0; i < ALS_D; i++) {
            for (int j = 0; j < ALS_D; j++)
                XtX[i*ALS_D + j] += all[e][i] * all[e][j];
            Xty[i] += rs[e] * all[e][i];
        }
    }
    for (int i = 0; i < ALS_D; i++) XtX[i*ALS_D + i] += ALS_LAMBDA * 3.0;

    double M[ALS_D][ALS_D + 1];
    for (int i = 0; i < ALS_D; i++) {
        for (int j = 0; j < ALS_D; j++) M[i][j] = XtX[i*ALS_D + j];
        M[i][ALS_D] = Xty[i];
    }
    for (int p = 0; p < ALS_D; p++) {
        int pivot = p;
        for (int r = p+1; r < ALS_D; r++) if (fabs(M[r][p]) > fabs(M[pivot][p])) pivot = r;
        if (pivot != p) for (int j = 0; j <= ALS_D; j++) { double t=M[p][j]; M[p][j]=M[pivot][j]; M[pivot][j]=t; }
        for (int r = p+1; r < ALS_D; r++) {
            double f = M[r][p]/M[p][p];
            for (int j = p; j <= ALS_D; j++) M[r][j] -= f * M[p][j];
        }
    }
    double expected[ALS_D];
    for (int i = ALS_D-1; i >= 0; i--) {
        double s = M[i][ALS_D];
        for (int j = i+1; j < ALS_D; j++) s -= M[i][j] * expected[j];
        expected[i] = s / M[i][i];
    }

    double max_err = 0;
    for (int d = 0; d < ALS_D; d++) {
        double got = ctx.factors[(size_t)0 * ALS_D + d];
        double e = fabs(got - expected[d]);
        if (e > max_err) max_err = e;
    }
    if (max_err > 1e-9) {
        fprintf(stderr, "als_update: max err %g > 1e-9\n", max_err);
        return 1;
    }
    printf("als_update: 1-vertex hand-computed solve max-err = %g\n", max_err);

    als_free(&ctx);
    return 0;
}
