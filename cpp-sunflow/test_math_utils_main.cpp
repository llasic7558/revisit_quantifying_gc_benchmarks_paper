#include "math/math_utils.hpp"

#include <cmath>
#include <iostream>

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-6f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    namespace MU = org::sunflow::math::MathUtils;

    require(MU::clamp(9, 1, 4) == 4, "int clamp high");
    require(MU::clamp(-2, 1, 4) == 1, "int clamp low");
    require(MU::clamp(3, 1, 4) == 3, "int clamp middle");
    require(close(MU::clamp(0.25f, 0.0f, 1.0f), 0.25f), "float clamp middle");
    require(MU::clamp(-2.0, -1.0, 1.0) == -1.0, "double clamp low");

    require(MU::min(3, 1, 2) == 1, "int min3");
    require(close(MU::min(3.0f, -1.0f, 2.0f), -1.0f), "float min3");
    require(MU::min(4.0, 3.0, 2.0) == 2.0, "double min3");
    require(close(MU::min(4.0f, 3.0f, 2.0f, 1.0f), 1.0f), "float min4");

    require(MU::max(3, 1, 2) == 3, "int max3");
    require(close(MU::max(3.0f, -1.0f, 2.0f), 3.0f), "float max3");
    require(MU::max(4.0, 3.0, 2.0) == 4.0, "double max3");
    require(close(MU::max(4.0f, 3.0f, 2.0f, 5.0f), 5.0f), "float max4");

    require(close(MU::smoothStep(0.0f, 1.0f, -1.0f), 0.0f), "smooth low");
    require(close(MU::smoothStep(0.0f, 1.0f, 2.0f), 1.0f), "smooth high");
    require(close(MU::smoothStep(0.0f, 1.0f, 0.5f), 0.5f), "smooth mid");
    require(close(MU::fastPow(4.0f, 0.5f), 2.0f, 0.08f), "fastPow approximate");

    return 0;
}
