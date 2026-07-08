#ifndef CPP_GRAPHCHI_GRAPH_CHI_ENGINE_HPP
#define CPP_GRAPHCHI_GRAPH_CHI_ENGINE_HPP

#include "als_matrix_factorization.hpp"
#include "chi_vertex.hpp"
#include "graph_chi_context.hpp"
#include "memory_shard.hpp"
#include <cstdint>
#include <vector>

namespace cpp_graphchi {

struct EngineConfig {
    int     num_iterations = ALSMatrixFactorization::kNiters;
    int64_t target_subinterval_edges = 1000000;
};

// Single-threaded sliding-window engine. Splits each shard into sub-intervals
// by edge budget (once, in the constructor), then run_iteration() sweeps all
// sub-intervals in order, materializing a ChiVertex window per sub-interval
// and calling program.update() on each vertex in ascending id order.
class GraphChiEngine {
public:
    GraphChiEngine(std::vector<MemoryShard>& shards, EngineConfig cfg);
    void run_iteration(ALSMatrixFactorization& program, const GraphChiContext& ctx);

private:
    struct SubInterval { int shard; int32_t vid_lo; int32_t vid_hi; };

    std::vector<ChiVertex> load_window(int shard, int32_t vid_lo, int32_t vid_hi) const;

    std::vector<MemoryShard>& shards_;
    EngineConfig cfg_;
    std::vector<SubInterval> subintervals_;
};

}  // namespace cpp_graphchi
#endif
