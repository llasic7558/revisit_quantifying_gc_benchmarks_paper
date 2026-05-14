#ifndef CGRAPHCHI_ENGINE_H
#define CGRAPHCHI_ENGINE_H

#include "shard.h"
#include "als.h"
#include "thread_pool.h"

typedef struct {
    int     niters;
    int     chunk_size;
    int64_t target_subinterval_edges;
} EngineConfig;

void engine_run(Shard *shards, int nshards, AlsCtx *ctx,
                ThreadPool *pool, const EngineConfig *cfg);

#endif
