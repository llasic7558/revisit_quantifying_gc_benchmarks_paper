#include "linalg.hpp"
#include <cmath>
#include <cstdio>

int main() {
    using namespace cpp_graphchi;
    RealMatrix a(2, 2);
    a(0, 0) = 4; a(0, 1) = 1; a(1, 0) = 1; a(1, 1) = 3;
    RealVector b(2);
    b.add_to_entry(0, 1.0); b.add_to_entry(1, 2.0);

    CholeskyDecomposition chol(a);
    if (!chol.is_spd()) { std::fprintf(stderr, "expected SPD\n"); return 1; }
    RealVector x = chol.solve(b);

    const double x0 = 1.0 / 11.0, x1 = 7.0 / 11.0;
    if (std::fabs(x[0] - x0) > 1e-12 || std::fabs(x[1] - x1) > 1e-12) {
        std::fprintf(stderr, "solve wrong: [%.15g %.15g] want [%.15g %.15g]\n",
                     x[0], x[1], x0, x1);
        return 1;
    }
    // Non-SPD detection: [[1,2],[2,1]] is indefinite.
    RealMatrix ni(2, 2);
    ni(0, 0) = 1; ni(0, 1) = 2; ni(1, 0) = 2; ni(1, 1) = 1;
    CholeskyDecomposition c2(ni);
    if (c2.is_spd()) { std::fprintf(stderr, "indefinite matrix reported SPD\n"); return 1; }

    std::printf("linalg: SPD solve + non-SPD detection correct\n");
    return 0;
}
