#include "sharder.h"
#include "shard.h"
#include "engine.h"
#include "als.h"
#include "thread_pool.h"
#include "alloc_track.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    Shard *shards = NULL;
    int32_t NL, NR;
    if (sharder_build("fixtures/tiny.mm", 2, &shards, &NL, &NR) != 0) {
        fprintf(stderr, "sharder failed\n"); return 1;
    }

    AlsCtx ctx;
    als_init_factors(&ctx, NL, NR, 42);

    ThreadPool *p = pool_create(1);
    alloc_track_enable(1);
    alloc_track_reset();
    EngineConfig ec = {
        .niters = ALS_NITERS,
        .chunk_size = 64,
        .target_subinterval_edges = 5,   /* tiny: force multiple sub-intervals */
    };
    engine_run(shards, 2, &ctx, p, &ec);
    alloc_track_enable(0);
    pool_destroy(p);

    FILE *f = fopen("fixtures/tiny_factors_seed42.txt", "r");
    if (!f) { perror("fixtures/tiny_factors_seed42.txt"); return 1; }
    double max_err = 0;
    int idx = 0;
    int N = NL + NR;
    char line[64];
    for (int v = 0; v < N; v++) {
        for (int d = 0; d < ALS_D; d++) {
            if (!fgets(line, sizeof(line), f)) {
                fprintf(stderr, "ref short at v=%d d=%d\n", v, d); return 1;
            }
            double exp = strtod(line, NULL);
            double got = ctx.factors[(size_t)v * ALS_D + d];
            double e = fabs(got - exp);
            if (e > max_err) max_err = e;
            idx++;
        }
    }
    fclose(f);
    (void)idx;

    if (max_err > 1e-9) {
        fprintf(stderr, "engine: max factor error %g > 1e-9\n", max_err);
        return 1;
    }
    printf("engine: tiny.mm 5 iters, max factor error = %g\n", max_err);
    alloc_track_report();

    for (int k = 0; k < 2; k++) shard_free(&shards[k]);
    free(shards);
    als_free(&ctx);
    return 0;
}
