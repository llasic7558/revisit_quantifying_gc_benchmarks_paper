#include "als_matrix_factorization.hpp"
#include "linalg.hpp"
#include <cmath>

namespace cpp_graphchi {

void ALSMatrixFactorization::update(const ChiVertex& v, const GraphChiContext& ctx) {
    const int e_count = v.num_edges();
    if (e_count == 0) return;

    // Per-update heap workspaces (Eigen dynamic → mirrors Java's
    // new BlockRealMatrix(D,D) + new ArrayRealVector(D)).
    RealMatrix XtX(kD, kD);
    RealVector Xty(kD);

    for (int e = 0; e < e_count; e++) {
        const ChiEdge& edge = v.edge(e);
        const double* neigh = factors_.row(edge.neighbor);
        const float rating = edge.weight;
        for (int i = 0; i < kD; i++) {
            const double ni = neigh[i];
            for (int j = 0; j < kD; j++) XtX.add_to_entry(i, j, ni * neigh[j]);
            Xty.add_to_entry(i, static_cast<double>(rating) * ni);
        }
    }

    const double reg = kLambda * static_cast<double>(e_count);
    for (int i = 0; i < kD; i++) XtX.add_to_entry(i, i, reg);

    CholeskyDecomposition chol(XtX);
    if (chol.is_spd()) {
        const RealVector x = chol.solve(Xty);
        double* dst = factors_.row(v.id());
        for (int i = 0; i < kD; i++) dst[i] = x[i];
    } else {
        npd_count_++;
    }

    if (ctx.measure) {
        const double* uf = factors_.row(v.id());
        for (int e = 0; e < e_count; e++) {
            const ChiEdge& edge = v.edge(e);
            const double* nf = factors_.row(edge.neighbor);
            double pred = 0.0;
            for (int i = 0; i < kD; i++) pred += uf[i] * nf[i];
            const double err = pred - static_cast<double>(edge.weight);
            rmse_sq_ += err * err;
            edges_seen_++;
        }
    }
}

double ALSMatrixFactorization::rmse() const {
    return edges_seen_ ? std::sqrt(rmse_sq_ / static_cast<double>(edges_seen_)) : 0.0;
}

}  // namespace cpp_graphchi
