#ifndef CGRAPHCHI_SHARD_H
#define CGRAPHCHI_SHARD_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    int32_t  vid_lo;
    int32_t  vid_hi;
    int64_t  num_edges;
    int32_t *src;
    int32_t *dst;
    float   *weight;
    int32_t  src_min, src_max;
    int64_t *src_offsets;
} Shard;

void shard_init(Shard *s, int32_t vid_lo, int32_t vid_hi);
void shard_free(Shard *s);
void shard_alloc_arrays(Shard *s, int64_t num_edges);
void shard_build_src_offsets(Shard *s);
void shard_src_range(const Shard *s, int32_t src_lo, int32_t src_hi,
                     int64_t *out_first, int64_t *out_last);

#endif
