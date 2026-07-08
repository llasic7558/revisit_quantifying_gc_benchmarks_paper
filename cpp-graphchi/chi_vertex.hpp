#ifndef CPP_GRAPHCHI_CHI_VERTEX_HPP
#define CPP_GRAPHCHI_CHI_VERTEX_HPP

#include <cstdint>
#include <vector>

namespace cpp_graphchi {

// One incident edge: the neighbor vertex id and the rating weight.
// (Folds Java's ChiEdge + ChiPointer-into-edge-data into one value.)
struct ChiEdge {
    int32_t neighbor;
    float   weight;
};

// A vertex in the current sub-interval window. Its edge list is a per-vertex
// heap vector, constructed/destroyed each sub-interval — mirroring Java's
// per-interval new ChiVertex / ChiEdge[] churn.
class ChiVertex {
public:
    explicit ChiVertex(int32_t id) : id_(id) {}
    int32_t id() const { return id_; }
    void reserve(int32_t cap) { if (cap > 0) edges_.reserve(static_cast<size_t>(cap)); }
    void add_edge(int32_t neighbor, float weight) { edges_.push_back({neighbor, weight}); }
    int32_t num_edges() const { return static_cast<int32_t>(edges_.size()); }
    const ChiEdge& edge(int32_t i) const { return edges_[static_cast<size_t>(i)]; }
private:
    int32_t id_;
    std::vector<ChiEdge> edges_;
};

}  // namespace cpp_graphchi
#endif
