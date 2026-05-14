#include "mm_loader.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int starts_with_ci(const char *s, const char *prefix) {
    while (*prefix) {
        if (tolower((unsigned char)*s++) != tolower((unsigned char)*prefix++)) return 0;
    }
    return 1;
}

int mm_open(MmReader *r, const char *path) {
    memset(r, 0, sizeof(*r));
    r->fp = fopen(path, "r");
    if (!r->fp) return -1;

    char buf[512];
    if (!fgets(buf, sizeof(buf), r->fp)) return -1;
    if (!starts_with_ci(buf, "%%matrixmarket")) {
        fprintf(stderr, "mm_open: bad header: %s", buf);
        return -1;
    }
    do {
        if (!fgets(buf, sizeof(buf), r->fp)) return -1;
    } while (buf[0] == '%' || buf[0] == '\n' || buf[0] == '\r');

    long long nr, nc, nz;
    if (sscanf(buf, "%lld %lld %lld", &nr, &nc, &nz) != 3) {
        fprintf(stderr, "mm_open: bad dimension line: %s", buf);
        return -1;
    }
    r->nrows = nr; r->ncols = nc; r->nnz = nz;
    return 0;
}

int mm_next_edge(MmReader *r, int32_t *out_src, int32_t *out_dst, float *out_w) {
    char buf[256];
    if (!fgets(buf, sizeof(buf), r->fp)) return 0;
    long long row, col;
    double val;
    int n = sscanf(buf, "%lld %lld %lf", &row, &col, &val);
    if (n < 2) return -1;
    if (n == 2) val = 1.0;
    if (row < 1 || row > r->nrows || col < 1 || col > r->ncols) {
        fprintf(stderr, "mm: out-of-range edge %lld %lld\n", row, col);
        return -1;
    }
    *out_src = (int32_t)(row - 1);
    *out_dst = (int32_t)(col - 1);
    *out_w   = (float)val;
    r->edges_read++;
    return 1;
}

void mm_close(MmReader *r) {
    if (r->fp) fclose(r->fp);
    r->fp = NULL;
}
