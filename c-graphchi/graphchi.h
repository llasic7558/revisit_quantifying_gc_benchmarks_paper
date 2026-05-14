#ifndef CGRAPHCHI_GRAPHCHI_H
#define CGRAPHCHI_GRAPHCHI_H

#include <stdint.h>

typedef enum { SIZE_SMALL, SIZE_DEFAULT, SIZE_LARGE } RunSize;

typedef struct {
    RunSize  size;
    int      nthreads;
    int      iters;
    int64_t  seed;
    int      alloc_stats;
    const char *write_factors;
    const char *dump_rmse;
    const char *dataset_path;
    int      nshards;
} Options;

int graphchi_run(const Options *opts);

#endif
