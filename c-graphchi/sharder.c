#include "sharder.h"
#include <stdlib.h>
#include <string.h>

static void compute_intervals(int32_t NV, int nshards,
                              int32_t *out_lo, int32_t *out_hi) {
    int32_t per = (NV + nshards - 1) / nshards;
    for (int i = 0; i < nshards; i++) {
        out_lo[i] = i * per;
        out_hi[i] = (i + 1) * per;
        if (out_hi[i] > NV) out_hi[i] = NV;
    }
}

typedef struct {
    int32_t src, dst;
    float   weight;
} EdgeTriple;

static int edge_cmp(const void *a, const void *b) {
    const EdgeTriple *ea = a, *eb = b;
    if (ea->src != eb->src) return ea->src < eb->src ? -1 : 1;
    if (ea->dst != eb->dst) return ea->dst < eb->dst ? -1 : 1;
    return 0;
}

int sharder_build(const char *mm_path, int nshards,
                  Shard **out_shards, int32_t *out_NL, int32_t *out_NR) {
    MmReader r;
    if (mm_open(&r, mm_path) != 0) return -1;

    int32_t NL = (int32_t)r.nrows;
    int32_t NR = (int32_t)r.ncols;
    int32_t NV = NL + NR;
    *out_NL = NL; *out_NR = NR;

    int32_t *lo = malloc(nshards * sizeof(int32_t));
    int32_t *hi = malloc(nshards * sizeof(int32_t));
    compute_intervals(NV, nshards, lo, hi);

    int64_t *counts = calloc(nshards, sizeof(int64_t));
    {
        int32_t s, d; float w;
        int rc;
        while ((rc = mm_next_edge(&r, &s, &d, &w)) == 1) {
            int32_t dst_v = NL + d;
            for (int k = 0; k < nshards; k++) {
                if (dst_v >= lo[k] && dst_v < hi[k]) { counts[k]++; break; }
            }
        }
        if (rc < 0) { mm_close(&r); free(counts); free(lo); free(hi); return -1; }
    }
    mm_close(&r);

    Shard *shards = calloc(nshards, sizeof(Shard));
    EdgeTriple **buf = calloc(nshards, sizeof(EdgeTriple *));
    int64_t   *fill = calloc(nshards, sizeof(int64_t));
    for (int k = 0; k < nshards; k++) {
        shard_init(&shards[k], lo[k], hi[k]);
        buf[k] = malloc(counts[k] * sizeof(EdgeTriple));
        fill[k] = 0;
    }

    if (mm_open(&r, mm_path) != 0) {
        for (int k = 0; k < nshards; k++) free(buf[k]);
        free(buf); free(fill); free(counts); free(lo); free(hi);
        free(shards); return -1;
    }
    {
        int32_t s, d; float w;
        int rc;
        while ((rc = mm_next_edge(&r, &s, &d, &w)) == 1) {
            int32_t dst_v = NL + d;
            for (int k = 0; k < nshards; k++) {
                if (dst_v >= lo[k] && dst_v < hi[k]) {
                    EdgeTriple *e = &buf[k][fill[k]++];
                    e->src = s;
                    e->dst = dst_v;
                    e->weight = w;
                    break;
                }
            }
        }
        if (rc < 0) {
            mm_close(&r);
            for (int k = 0; k < nshards; k++) { free(buf[k]); shard_free(&shards[k]); }
            free(buf); free(fill); free(counts); free(lo); free(hi); free(shards);
            return -1;
        }
    }
    mm_close(&r);

    for (int k = 0; k < nshards; k++) {
        qsort(buf[k], counts[k], sizeof(EdgeTriple), edge_cmp);
        shard_alloc_arrays(&shards[k], counts[k]);
        for (int64_t i = 0; i < counts[k]; i++) {
            shards[k].src   [i] = buf[k][i].src;
            shards[k].dst   [i] = buf[k][i].dst;
            shards[k].weight[i] = buf[k][i].weight;
        }
        shard_build_src_offsets(&shards[k]);
        free(buf[k]);
    }

    free(buf); free(fill); free(counts); free(lo); free(hi);
    *out_shards = shards;
    return 0;
}
