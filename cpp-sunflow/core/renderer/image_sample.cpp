#include "image_sample.hpp"

#include "../shading_state.hpp"
#include "../../math/vector3.hpp"

#include <cmath>
#include <iostream>

namespace org { namespace sunflow { namespace core { namespace renderer {

ImageSample::ImageSample(float rx_, float ry_, int i_)
    : rx(rx_), ry(ry_), i(i_), n(0), c(), alpha(0.0f), instance(nullptr), shader(nullptr),
      nx(1.0f), ny(1.0f), nz(1.0f), hasColor_(false) {}

void ImageSample::set(ShadingState* state) {
    if (!state || !state->result) {
        c = *image::Color::BLACK;
    } else {
        c = *state->result;
        checkNanInf();
        shader = state->shader;
        instance = state->instance;
        if (state->n) {
            nx = state->n->x;
            ny = state->n->y;
            nz = state->n->z;
        }
    }
    n = 1;
    hasColor_ = true;
}

void ImageSample::add(ShadingState* state) {
    if (n == 0) {
        c = *image::Color::BLACK;
        hasColor_ = true;
    }
    if (state && state->result) {
        c.add(*state->result);
        checkNanInf();
    }
    ++n;
}

void ImageSample::scale(float s) {
    c.mul(s);
}

bool ImageSample::processed() const {
    return hasColor_;
}

bool ImageSample::sampled() const {
    return n > 0;
}

bool ImageSample::isDifferent(const ImageSample& sample, float thresh) const {
    if (instance != sample.instance) {
        return true;
    }
    if (shader != sample.shader) {
        return true;
    }
    if (image::Color::hasContrast(c, sample.c, thresh)) {
        return true;
    }
    float dot = nx * sample.nx + ny * sample.ny + nz * sample.nz;
    return dot < 0.9f;
}

ImageSample& ImageSample::bilerp(ImageSample& result,
                                 const ImageSample& i00,
                                 const ImageSample& i01,
                                 const ImageSample& i10,
                                 const ImageSample& i11,
                                 float dx,
                                 float dy) {
    float k00 = (1.0f - dx) * (1.0f - dy);
    float k01 = (1.0f - dx) * dy;
    float k10 = dx * (1.0f - dy);
    float k11 = dx * dy;
    auto blended = image::Color::mul(k00, i00.c);
    blended->madd(k01, i01.c);
    blended->madd(k10, i10.c);
    blended->madd(k11, i11.c);
    result.c = *blended;
    result.hasColor_ = true;
    return result;
}

void ImageSample::checkNanInf() const {
    if (c.isNan()) {
        std::cerr << "NaN shading sample!\n";
    } else if (c.isInf()) {
        std::cerr << "Inf shading sample!\n";
    }
}

}}}}  // namespace org::sunflow::core::renderer
