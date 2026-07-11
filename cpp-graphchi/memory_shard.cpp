#include "memory_shard.hpp"
#include <algorithm>

namespace cpp_graphchi {

void MemoryShard::build_src_offsets() {
    const int64_t n = num_edges();
    if (n == 0) { src_min_ = 0; src_max_ = -1; src_offsets_.clear(); return; }
    src_min_ = src[0];
    src_max_ = src[static_cast<size_t>(n) - 1];
    const int64_t range = static_cast<int64_t>(src_max_) - src_min_ + 1;
    // src_offsets_[k] = index of first edge with src == src_min_ + k;
    // final entry = n (sentinel).
    src_offsets_.assign(static_cast<size_t>(range + 1), n);
    int64_t e = 0;
    for (int64_t k = 0; k < range; k++) {
        const int32_t want = src_min_ + static_cast<int32_t>(k);
        while (e < n && src[static_cast<size_t>(e)] < want) e++;
        src_offsets_[static_cast<size_t>(k)] = e;
    }
    src_offsets_[static_cast<size_t>(range)] = n;
}

void MemoryShard::src_range(int32_t src_lo, int32_t src_hi,
                            int64_t& first, int64_t& last) const {
    const int64_t n = num_edges();
    if (n == 0 || src_hi <= src_min_ || src_lo > src_max_) { first = 0; last = 0; return; }
    const int32_t lo = std::max(src_lo, src_min_);
    const int32_t hi = std::min(src_hi, static_cast<int32_t>(src_max_ + 1));  // exclusive
    // Dense-index (O(1)) lookup into src_offsets_.
    first = src_offsets_[static_cast<size_t>(lo - src_min_)];
    last  = src_offsets_[static_cast<size_t>(hi - src_min_)];
}

}  // namespace cpp_graphchi
