#ifndef CPP_GRAPHCHI_SHARD_LOADER_HPP
#define CPP_GRAPHCHI_SHARD_LOADER_HPP

#include "memory_shard.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace cpp_graphchi {

struct LoadedGraph {
    std::vector<MemoryShard> shards;
    int32_t NL = 0;            // number of left (row) vertices
    int32_t NR = 0;            // number of right (column) vertices
    int32_t num_vertices = 0;  // last_vid[nshards-1] + 1
    int64_t total_edges = 0;
};

// Load GraphChi-Java's pre-sharded binary representation. `base` is the path
// prefix, e.g. "../dacapo-23.11-MR2-chopin/dat/graphchi/netflix_mm_10K".
// Runs OUTSIDE the timed region. Throws std::runtime_error on failure.
LoadedGraph load_pre_sharded(const std::string& base, int nshards);

}  // namespace cpp_graphchi
#endif
