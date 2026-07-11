#ifndef CPP_GRAPHCHI_MEMORY_SHARD_HPP
#define CPP_GRAPHCHI_MEMORY_SHARD_HPP

#include "vertex_interval.hpp"
#include <cstdint>
#include <vector>

namespace cpp_graphchi {

// One memory shard: edges whose destination lies in [vid_lo, vid_hi), held as
// split (src, dst, weight) arrays plus a CSR-style src_offsets index for
// range queries by source vertex. Mirrors c-graphchi's Shard.
class MemoryShard {
public:
    MemoryShard(int32_t vid_lo, int32_t vid_hi)
        : interval_{vid_lo, vid_hi} {}

    // Public split arrays — filled by the loader (Task 6).
    std::vector<int32_t> src;
    std::vector<int32_t> dst;
    std::vector<float>   weight;

    void alloc_arrays(int64_t num_edges) {
        src.assign(static_cast<size_t>(num_edges), 0);
        dst.assign(static_cast<size_t>(num_edges), 0);
        weight.assign(static_cast<size_t>(num_edges), 0.0f);
    }

    // Build src_offsets so src_range() can do dense-index (O(1)) lookup by source vertex.
    // Assumes edges are ordered by ascending src (as the loader emits them).
    void build_src_offsets();

    // Half-open edge index range [first, last) whose src is in [src_lo, src_hi).
    // Dense-index (O(1)) lookup via src_offsets.
    void src_range(int32_t src_lo, int32_t src_hi, int64_t& first, int64_t& last) const;

    int64_t num_edges() const { return static_cast<int64_t>(src.size()); }
    int32_t vid_lo() const { return interval_.vid_lo; }
    int32_t vid_hi() const { return interval_.vid_hi; }
    const VertexInterval& interval() const { return interval_; }

private:
    VertexInterval interval_;
    int32_t src_min_ = 0;
    int32_t src_max_ = -1;
    std::vector<int64_t> src_offsets_;  // size (src_max_ - src_min_ + 2)
};

}  // namespace cpp_graphchi
#endif
