#ifndef CPP_GRAPHCHI_ALS_MATRIX_FACTORIZATION_HPP
#define CPP_GRAPHCHI_ALS_MATRIX_FACTORIZATION_HPP

#include "chi_vertex.hpp"
#include "graph_chi_context.hpp"
#include "huge_double_matrix.hpp"
#include <cstdint>

namespace cpp_graphchi {

// The DaCapo ALS app: for each vertex, solve a D-dim ridge-regularized least
// squares against its neighbors' current factors via a Cholesky decomposition.
class ALSMatrixFactorization {
public:
    static constexpr int    kD      = 20;
    static constexpr double kLambda = 0.065;
    static constexpr int    kNiters = 5;

    explicit ALSMatrixFactorization(HugeDoubleMatrix& factors) : factors_(factors) {}

    void begin_iteration() { rmse_sq_ = 0.0; edges_seen_ = 0; }
    void update(const ChiVertex& v, const GraphChiContext& ctx);
    double rmse() const;
    int64_t npd_count() const { return npd_count_; }

private:
    HugeDoubleMatrix& factors_;
    double  rmse_sq_    = 0.0;
    int64_t edges_seen_ = 0;
    int64_t npd_count_  = 0;
};

}  // namespace cpp_graphchi
#endif
