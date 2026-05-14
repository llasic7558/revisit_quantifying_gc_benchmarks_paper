#ifndef CGRAPHCHI_CHOLESKY_H
#define CGRAPHCHI_CHOLESKY_H

#include <stddef.h>

int  cholesky_decompose(double *A, int n);
void cholesky_solve(const double *L, double *b, int n);

#endif
