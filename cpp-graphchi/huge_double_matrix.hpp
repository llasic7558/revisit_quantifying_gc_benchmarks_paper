#ifndef CPP_GRAPHCHI_HUGE_DOUBLE_MATRIX_HPP
#define CPP_GRAPHCHI_HUGE_DOUBLE_MATRIX_HPP

#include "java_random.hpp"
#include <cstdint>
#include <vector>

namespace cpp_graphchi {

// Dense row-major store of the latent factor vectors for all N vertices.
// Allocated once at startup (outside the timed region), like Java's
// HugeDoubleMatrix backing blocks.
class HugeDoubleMatrix {
public:
    HugeDoubleMatrix(int32_t nrows, int32_t ncols)
        : nrows_(nrows), ncols_(ncols),
          data_(static_cast<size_t>(nrows) * static_cast<size_t>(ncols)) {}

    // Fill row-major (vertex-major, dimension-minor) to match c-graphchi's
    // als_init_factors ordering, so seed=42 reproduces the same factors.
    void randomize(JavaRandom& rng) {
        for (double& x : data_) x = rng.next_double();
    }

    double* row(int32_t r) { return &data_[static_cast<size_t>(r) * ncols_]; }
    const double* row(int32_t r) const { return &data_[static_cast<size_t>(r) * ncols_]; }
    int32_t num_rows() const { return nrows_; }
    int32_t num_cols() const { return ncols_; }

private:
    int32_t nrows_;
    int32_t ncols_;
    std::vector<double> data_;
};

}  // namespace cpp_graphchi
#endif
