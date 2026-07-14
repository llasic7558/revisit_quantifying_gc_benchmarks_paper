#include "math/qmc.hpp"

#include <cmath>
#include <iostream>
#include <vector>

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(double a, double b, double eps = 1.0e-12) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    namespace Q = org::sunflow::math::QMC;

    require(close(Q::halton(0, 0), 0.0), "halton d0 i0");
    require(close(Q::halton(0, 1), 0.5), "halton d0 i1");
    require(close(Q::halton(0, 2), 0.25), "halton d0 i2");
    require(close(Q::halton(0, 3), 0.75), "halton d0 i3");

    require(close(Q::halton(1, 1), 1.0 / 3.0), "halton d1 i1");
    require(close(Q::halton(1, 2), 2.0 / 3.0), "halton d1 i2");
    require(close(Q::halton(1, 3), 1.0 / 9.0), "halton d1 i3");

    require(close(Q::halton(2, 1), 0.6000000000000001), "faure halton d2 i1");
    require(close(Q::halton(2, 2), 0.4), "faure halton d2 i2");
    require(close(Q::halton(2, 3), 0.2), "faure halton d2 i3");

    require(close(Q::riVDC(1, 0), 0.5), "riVDC no scramble");
    require(close(Q::riVDC(1, 1), 0.50000000023283064365), "riVDC scramble");
    require(close(Q::riS(1, 0), -0.5), "riS signed java semantics");
    require(close(Q::riLP(1, 0), -0.5), "riLP signed java semantics");
    require(close(Q::mod1(2.75), 0.75), "mod1");

    std::vector<int> sigma = Q::generateSigmaTable(8);
    std::vector<int> expected{0, 4, 2, 6, 1, 5, 3, 7};
    require(sigma == expected, "sigma table");

    return 0;
}
