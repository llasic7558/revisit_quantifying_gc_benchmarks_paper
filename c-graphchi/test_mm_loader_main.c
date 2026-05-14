#include "mm_loader.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    MmReader r;
    if (mm_open(&r, "fixtures/tiny.mm") != 0) {
        fprintf(stderr, "open failed\n"); return 1;
    }
    if (r.nrows != 5 || r.ncols != 4 || r.nnz != 20) {
        fprintf(stderr, "bad dims: %lld %lld %lld\n",
                (long long)r.nrows, (long long)r.ncols, (long long)r.nnz);
        return 1;
    }

    int32_t src, dst; float w;
    int32_t first_src, first_dst; float first_w;
    int rc = mm_next_edge(&r, &first_src, &first_dst, &first_w);
    if (rc != 1 || first_src != 0 || first_dst != 0 || first_w != 5.0f) {
        fprintf(stderr, "first edge wrong: rc=%d %d %d %g\n", rc, first_src, first_dst, first_w);
        return 1;
    }
    int count = 1;
    while ((rc = mm_next_edge(&r, &src, &dst, &w)) == 1) count++;
    if (rc != 0 || count != 20) {
        fprintf(stderr, "edge count %d (rc=%d), expected 20\n", count, rc); return 1;
    }
    mm_close(&r);
    printf("mm_loader: read %d edges, dims 5x4 nnz=20\n", count);
    return 0;
}
