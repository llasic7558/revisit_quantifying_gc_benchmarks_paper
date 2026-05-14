#ifndef CGRAPHCHI_CHI_BINARY_H
#define CGRAPHCHI_CHI_BINARY_H

#include "shard.h"
#include <stdint.h>

/* Load GraphChi-Java's pre-sharded binary representation of a graph into
   our in-memory Shard[] structure. base is the path prefix, e.g.
   "dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K". nshards is the
   shard count to use (typically 2 for small/default, 4 for large).

   Reads:
     <base>.<nshards>.intervalsjava  — per-shard last-vid (text)
     <base>.<nshards>.vtranslate     — vertex_interval_length (text)
     <base>.matrixinfo               — NL NR NNZ (text)
     <base>.edata_java.<k>_<nshards>.adj           — per-src adjacency (binary)
     <base>.edata_java.e4B.<k>_<nshards>.Z._blockdir_4194304/<block> — zlib-compressed floats
     <base>.edata_java.e4B.<k>_<nshards>.size      — uncompressed byte count (text)

   The edge weights in the e4B blockdir are paired with (src, dst) pairs
   from the adj file in the order they are decoded (which is src-ascending,
   then dst-ascending for edges belonging to this shard's dst interval).

   Returns 0 on success, populates *out_shards, *out_NL, *out_NR,
   *out_num_vertices (= last_vid[nshards-1] + 1, the total vertex ID
   space matching Java's getNumVertices()), *out_nnz (total edges).
   Caller owns the returned Shard* array (use shard_free + free). */
int chi_binary_load(const char *base, int nshards,
                    Shard **out_shards, int32_t *out_NL, int32_t *out_NR,
                    int32_t *out_num_vertices, int64_t *out_nnz);

#endif
