#ifndef CPP_GRAPHCHI_VERTEX_INTERVAL_HPP
#define CPP_GRAPHCHI_VERTEX_INTERVAL_HPP

#include <cstdint>

namespace cpp_graphchi {

// A half-open contiguous range of vertex ids [vid_lo, vid_hi) owned by a shard.
struct VertexInterval {
    int32_t vid_lo;
    int32_t vid_hi;  // exclusive
};

}  // namespace cpp_graphchi
#endif
