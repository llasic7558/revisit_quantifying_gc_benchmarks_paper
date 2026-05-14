#include "cholesky.h"
#include <math.h>

int cholesky_decompose(double *A, int n) {
    for (int j = 0; j < n; j++) {
        double sum = A[j*n + j];
        for (int k = 0; k < j; k++) sum -= A[j*n + k] * A[j*n + k];
        if (sum <= 0.0) return -1;
        double Ljj = sqrt(sum);
        A[j*n + j] = Ljj;
        for (int i = j + 1; i < n; i++) {
            double s = A[i*n + j];
            for (int k = 0; k < j; k++) s -= A[i*n + k] * A[j*n + k];
            A[i*n + j] = s / Ljj;
        }
    }
    return 0;
}

void cholesky_solve(const double *L, double *b, int n) {
    for (int i = 0; i < n; i++) {
        double s = b[i];
        for (int k = 0; k < i; k++) s -= L[i*n + k] * b[k];
        b[i] = s / L[i*n + i];
    }
    for (int i = n - 1; i >= 0; i--) {
        double s = b[i];
        for (int k = i + 1; k < n; k++) s -= L[k*n + i] * b[k];
        b[i] = s / L[i*n + i];
    }
}
