#ifndef CGRAPHCHI_MM_LOADER_H
#define CGRAPHCHI_MM_LOADER_H

#include <stdio.h>
#include <stdint.h>

typedef struct {
    FILE   *fp;
    int64_t nrows;
    int64_t ncols;
    int64_t nnz;
    int64_t edges_read;
} MmReader;

int  mm_open(MmReader *r, const char *path);
int  mm_next_edge(MmReader *r, int32_t *out_src, int32_t *out_dst, float *out_w);
void mm_close(MmReader *r);

#endif
