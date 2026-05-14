#include "sharder.h"
#include "shard.h"
#include <stdio.h>
#include <stdlib.h>

static int64_t shard_total_edges(const Shard *shards, int n) {
    int64_t t = 0;
    for (int i = 0; i < n; i++) t += shards[i].num_edges;
    return t;
}

static int run_one(int nshards) {
    Shard *shards = NULL;
    int32_t NL, NR;
    if (sharder_build("fixtures/tiny.mm", nshards, &shards, &NL, &NR) != 0) {
        fprintf(stderr, "sharder_build failed for nshards=%d\n", nshards);
        return 1;
    }
    if (NL != 5 || NR != 4) { fprintf(stderr, "wrong NL/NR: %d %d\n", NL, NR); return 1; }
    int64_t total = shard_total_edges(shards, nshards);
    if (total != 20) {
        fprintf(stderr, "nshards=%d total edges %lld, expected 20\n", nshards, (long long)total); return 1;
    }
    for (int k = 0; k < nshards; k++) {
        for (int64_t i = 0; i < shards[k].num_edges; i++) {
            int32_t d = shards[k].dst[i];
            if (d < shards[k].vid_lo || d >= shards[k].vid_hi) {
                fprintf(stderr, "shard %d: dst %d outside [%d,%d)\n",
                        k, d, shards[k].vid_lo, shards[k].vid_hi);
                return 1;
            }
        }
        for (int64_t i = 1; i < shards[k].num_edges; i++) {
            if (shards[k].src[i] < shards[k].src[i-1] ||
                (shards[k].src[i] == shards[k].src[i-1] && shards[k].dst[i] < shards[k].dst[i-1])) {
                fprintf(stderr, "shard %d: edge %lld out of order\n", k, (long long)i);
                return 1;
            }
        }
    }
    for (int k = 0; k < nshards; k++) shard_free(&shards[k]);
    free(shards);
    return 0;
}

int main(void) {
    if (run_one(1)) return 1;
    if (run_one(2)) return 1;
    if (run_one(3)) return 1;
    printf("sharder: tiny.mm correctly sharded for K=1,2,3\n");
    return 0;
}
