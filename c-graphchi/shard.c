#include "shard.h"
#include "alloc_track.h"
#include <stdlib.h>
#include <string.h>

void shard_init(Shard *s, int32_t vid_lo, int32_t vid_hi) {
    memset(s, 0, sizeof(*s));
    s->vid_lo = vid_lo;
    s->vid_hi = vid_hi;
    s->src_min = INT32_MAX;
    s->src_max = INT32_MIN;
}

void shard_alloc_arrays(Shard *s, int64_t n) {
    s->num_edges = n;
    s->src    = TRACKED_MALLOC(n * sizeof(int32_t));
    s->dst    = TRACKED_MALLOC(n * sizeof(int32_t));
    s->weight = TRACKED_MALLOC(n * sizeof(float));
}

void shard_build_src_offsets(Shard *s) {
    if (s->num_edges == 0) {
        s->src_min = 0; s->src_max = -1;
        s->src_offsets = NULL;
        return;
    }
    s->src_min = s->src[0];
    s->src_max = s->src[s->num_edges - 1];
    int32_t span = s->src_max - s->src_min + 1;
    s->src_offsets = TRACKED_MALLOC((span + 1) * sizeof(int64_t));
    s->src_offsets[0] = 0;
    int64_t i = 0;
    for (int32_t v = 1; v <= span; v++) {
        while (i < s->num_edges && s->src[i] < s->src_min + v) i++;
        s->src_offsets[v] = i;
    }
}

void shard_src_range(const Shard *s, int32_t lo, int32_t hi,
                     int64_t *out_first, int64_t *out_last) {
    if (s->num_edges == 0 || lo > s->src_max || hi <= s->src_min) {
        *out_first = *out_last = 0; return;
    }
    int32_t lo_clamped = lo < s->src_min ? s->src_min : lo;
    int32_t hi_clamped = hi > s->src_max + 1 ? s->src_max + 1 : hi;
    *out_first = s->src_offsets[lo_clamped - s->src_min];
    *out_last  = s->src_offsets[hi_clamped - s->src_min];
}

void shard_free(Shard *s) {
    TRACKED_FREE(s->src);
    TRACKED_FREE(s->dst);
    TRACKED_FREE(s->weight);
    TRACKED_FREE(s->src_offsets);
    memset(s, 0, sizeof(*s));
}
