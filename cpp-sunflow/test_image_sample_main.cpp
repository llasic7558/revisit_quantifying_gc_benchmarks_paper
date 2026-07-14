#include "core/renderer/image_sample.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "image/color.hpp"
#include "math/vector3.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using org::sunflow::core::IntersectionState;
using org::sunflow::core::Ray;
using org::sunflow::core::ShadingState;
using org::sunflow::core::renderer::ImageSample;
using org::sunflow::image::Color;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-6f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    IntersectionState istate;
    auto ray = std::make_shared<Ray>();
    ShadingState state(nullptr, &istate, ray, 7, 4);
    state.result = std::make_shared<Color>(0.2f, 0.4f, 0.6f);
    state.n = std::make_shared<org::sunflow::math::Vector3>(0.0f, 0.0f, 1.0f);

    ImageSample sample(10.0f, 20.0f, 3);
    require(!sample.processed(), "new sample not processed");
    require(!sample.sampled(), "new sample not sampled");
    sample.set(&state);
    require(sample.processed(), "set marks processed");
    require(sample.sampled(), "set marks sampled");
    require(sample.n == 1, "set sample count");
    require(close(sample.c.getR(), 0.2f) && close(sample.c.getG(), 0.4f) &&
            close(sample.c.getB(), 0.6f), "set copies shading result");
    require(close(sample.nz, 1.0f), "set copies normal");

    ShadingState addState(nullptr, &istate, ray, 8, 4);
    addState.result = std::make_shared<Color>(0.1f, 0.1f, 0.1f);
    sample.add(&addState);
    require(sample.n == 2, "add increments sample count");
    require(close(sample.c.getR(), 0.3f) && close(sample.c.getG(), 0.5f) &&
            close(sample.c.getB(), 0.7f), "add accumulates result");
    sample.scale(0.5f);
    require(close(sample.c.getR(), 0.15f) && close(sample.c.getG(), 0.25f) &&
            close(sample.c.getB(), 0.35f), "scale multiplies color");

    ImageSample black(0.0f, 0.0f, 0);
    black.set(nullptr);
    require(black.processed() && black.sampled(), "null state produces processed black sample");
    require(black.c.isBlack(), "null state is black");

    ImageSample a(0.0f, 0.0f, 0);
    ImageSample b(0.0f, 0.0f, 0);
    a.set(&state);
    b.set(&state);
    require(!a.isDifferent(b, 1.0f), "matching samples not different");
    b.c = Color(10.0f, 10.0f, 10.0f);
    require(a.isDifferent(b, 0.1f), "contrast makes samples different");
    b.c = a.c;
    b.nz = -1.0f;
    require(a.isDifferent(b, 1.0f), "normal dot makes samples different");

    ImageSample i00(0.0f, 0.0f, 0);
    ImageSample i01(0.0f, 0.0f, 0);
    ImageSample i10(0.0f, 0.0f, 0);
    ImageSample i11(0.0f, 0.0f, 0);
    i00.c = Color(0.0f, 0.0f, 0.0f);
    i01.c = Color(0.0f, 1.0f, 0.0f);
    i10.c = Color(1.0f, 0.0f, 0.0f);
    i11.c = Color(1.0f, 1.0f, 0.0f);
    ImageSample out(0.0f, 0.0f, 0);
    ImageSample::bilerp(out, i00, i01, i10, i11, 0.25f, 0.5f);
    require(out.processed(), "bilerp marks processed");
    require(close(out.c.getR(), 0.25f) && close(out.c.getG(), 0.5f) &&
            close(out.c.getB(), 0.0f), "bilerp color");

    return 0;
}
