#include "cholesky.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D 20

static double A_orig[D*D];

static void build_spd(double *A) {
    double M[D*D];
    for (int i = 0; i < D; i++)
        for (int j = 0; j < D; j++)
            M[i*D + j] = ((double)((i*7 + j*3) % 11)) - 5.0;
    for (int i = 0; i < D; i++)
        for (int j = 0; j < D; j++) {
            double s = (i == j) ? 1e-3 : 0.0;
            for (int k = 0; k < D; k++) s += M[i*D + k] * M[j*D + k];
            A[i*D + j] = s;
        }
}

int main(void) {
    double A[D*D];
    build_spd(A);
    memcpy(A_orig, A, sizeof(A));

    double x_true[D], b[D];
    for (int i = 0; i < D; i++) x_true[i] = 0.1 * (i + 1);
    for (int i = 0; i < D; i++) {
        double s = 0;
        for (int j = 0; j < D; j++) s += A_orig[i*D + j] * x_true[j];
        b[i] = s;
    }

    if (cholesky_decompose(A, D) != 0) {
        fprintf(stderr, "decompose failed on SPD matrix\n");
        return 1;
    }
    cholesky_solve(A, b, D);
    double max_err = 0;
    for (int i = 0; i < D; i++) {
        double e = fabs(b[i] - x_true[i]);
        if (e > max_err) max_err = e;
    }
    if (max_err > 1e-9) {
        fprintf(stderr, "max solve error %g > 1e-9\n", max_err);
        return 1;
    }
    printf("cholesky: SPD round-trip max-err = %g\n", max_err);

    double bad[D*D];
    memset(bad, 0, sizeof(bad));
    for (int i = 0; i < D; i++) bad[i*D + i] = -1.0;
    if (cholesky_decompose(bad, D) == 0) {
        fprintf(stderr, "decompose should have failed on negative-diagonal matrix\n");
        return 1;
    }
    printf("cholesky: non-PSD correctly rejected\n");
    return 0;
}
