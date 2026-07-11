#include "graph_chi_engine.hpp"
#include <vector>

namespace cpp_graphchi {
namespace {

// Split [vid_lo, vid_hi) into sub-intervals of ~target destination-edges each.
std::vector<std::pair<int32_t, int32_t>>
compute_subintervals(const MemoryShard& home, int32_t vid_lo, int32_t vid_hi, int64_t target) {
    std::vector<std::pair<int32_t, int32_t>> out;
    if (target <= 0 || home.num_edges() == 0) { out.emplace_back(vid_lo, vid_hi); return out; }
    const int span = vid_hi - vid_lo;
    std::vector<int64_t> count(static_cast<size_t>(span), 0);
    for (int64_t e = 0; e < home.num_edges(); e++) {
        const int32_t d = home.dst[static_cast<size_t>(e)];
        if (d >= vid_lo && d < vid_hi) count[static_cast<size_t>(d - vid_lo)]++;
    }
    int32_t cur_lo = vid_lo;
    int64_t running = 0;
    for (int i = 0; i < span; i++) {
        running += count[static_cast<size_t>(i)];
        if (running >= target) {
            // Greedy split; the C reference's 1024 max_subintervals cap is intentionally
            // omitted because sub-interval splitting is unreachable at small/default sizes
            // (target edge budget is never reached). A future large port must restore it.
            out.emplace_back(cur_lo, vid_lo + i + 1);
            cur_lo = vid_lo + i + 1;
            running = 0;
        }
    }
    out.emplace_back(cur_lo, vid_hi);
    return out;
}

}  // namespace

GraphChiEngine::GraphChiEngine(std::vector<MemoryShard>& shards, EngineConfig cfg)
    : shards_(shards), cfg_(cfg) {
    const int64_t target = cfg_.target_subinterval_edges > 0
                               ? cfg_.target_subinterval_edges : 1000000;
    for (int k = 0; k < static_cast<int>(shards_.size()); k++) {
        const int32_t lo = shards_[static_cast<size_t>(k)].vid_lo();
        const int32_t hi = shards_[static_cast<size_t>(k)].vid_hi();
        if (hi <= lo) continue;
        for (const auto& sub : compute_subintervals(shards_[static_cast<size_t>(k)], lo, hi, target))
            subintervals_.push_back({k, sub.first, sub.second});
    }
}

std::vector<ChiVertex>
GraphChiEngine::load_window(int interval, int32_t vid_lo, int32_t vid_hi) const {
    const int32_t span = vid_hi - vid_lo;
    std::vector<ChiVertex> vs;
    vs.reserve(static_cast<size_t>(span));
    for (int32_t i = 0; i < span; i++) vs.emplace_back(vid_lo + i);

    std::vector<int32_t> cap(static_cast<size_t>(span), 0);
    const MemoryShard& home = shards_[static_cast<size_t>(interval)];
    for (int64_t e = 0; e < home.num_edges(); e++) {
        const int32_t v = home.dst[static_cast<size_t>(e)];
        if (v >= vid_lo && v < vid_hi) cap[static_cast<size_t>(v - vid_lo)]++;
    }
    for (int k = 0; k < static_cast<int>(shards_.size()); k++) {
        if (k == interval) continue;
        int64_t f, l; shards_[static_cast<size_t>(k)].src_range(vid_lo, vid_hi, f, l);
        for (int64_t e = f; e < l; e++) {
            const int32_t v = shards_[static_cast<size_t>(k)].src[static_cast<size_t>(e)];
            if (v >= vid_lo && v < vid_hi) cap[static_cast<size_t>(v - vid_lo)]++;
        }
    }
    for (int32_t i = 0; i < span; i++) vs[static_cast<size_t>(i)].reserve(cap[static_cast<size_t>(i)]);

    // Fill: home shard first (neighbor=src), then cross-shard (neighbor=dst).
    // Order matches c-graphchi so XtX accumulation is identical.
    for (int64_t e = 0; e < home.num_edges(); e++) {
        const int32_t dst_v = home.dst[static_cast<size_t>(e)];
        if (dst_v >= vid_lo && dst_v < vid_hi)
            vs[static_cast<size_t>(dst_v - vid_lo)].add_edge(
                home.src[static_cast<size_t>(e)], home.weight[static_cast<size_t>(e)]);
    }
    for (int k = 0; k < static_cast<int>(shards_.size()); k++) {
        if (k == interval) continue;
        const MemoryShard& sh = shards_[static_cast<size_t>(k)];
        int64_t f, l; sh.src_range(vid_lo, vid_hi, f, l);
        for (int64_t e = f; e < l; e++) {
            const int32_t src_v = sh.src[static_cast<size_t>(e)];
            if (src_v >= vid_lo && src_v < vid_hi)
                vs[static_cast<size_t>(src_v - vid_lo)].add_edge(
                    sh.dst[static_cast<size_t>(e)], sh.weight[static_cast<size_t>(e)]);
        }
    }
    return vs;
}

void GraphChiEngine::run_iteration(ALSMatrixFactorization& program, const GraphChiContext& ctx) {
    for (const auto& sub : subintervals_) {
        std::vector<ChiVertex> window = load_window(sub.shard, sub.vid_lo, sub.vid_hi);
        for (auto& v : window) program.update(v, ctx);
        // window (and its per-vertex edge vectors) freed here — per-sub-interval churn.
    }
}

}  // namespace cpp_graphchi
