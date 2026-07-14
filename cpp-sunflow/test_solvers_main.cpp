#include "math/solvers.hpp"

#include <cmath>
#include <iostream>

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(double a, double b, double eps = 1.0e-9) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    namespace S = org::sunflow::math::Solvers;

    auto q = S::solveQuadric(1.0, -5.0, 6.0);
    require(q.size() == 2, "quadric root count");
    require(close(q[0], 2.0) && close(q[1], 3.0), "quadric sorted roots");
    require(S::solveQuadric(1.0, 0.0, 1.0).empty(), "quadric no real roots");

    auto quartic4 = S::solveQuartic(1.0, 0.0, -5.0, 0.0, 4.0);
    require(quartic4.size() == 4, "quartic four roots count");
    require(close(quartic4[0], -2.0) && close(quartic4[1], -1.0) &&
            close(quartic4[2], 1.0) && close(quartic4[3], 2.0), "quartic four roots sorted");

    require(S::solveQuartic(1.0, 0.0, 0.0, 0.0, -1.0).empty(),
            "quartic upstream x4-1 behavior");
    require(S::solveQuartic(1.0, 0.0, 0.0, 0.0, 1.0).empty(), "quartic no real roots");

    return 0;
}
