#ifndef CPP_GRAPHCHI_GRAPH_CHI_CONTEXT_HPP
#define CPP_GRAPHCHI_GRAPH_CHI_CONTEXT_HPP

namespace cpp_graphchi {

// Per-iteration context handed to the program's update(). `measure` requests
// RMSE accumulation (true on the last iteration, or every iteration in
// --dump-rmse mode).
struct GraphChiContext {
    int  iteration = 0;
    int  num_iterations = 5;
    bool measure = false;
    bool is_last_iteration() const { return iteration == num_iterations - 1; }
};

}  // namespace cpp_graphchi
#endif
