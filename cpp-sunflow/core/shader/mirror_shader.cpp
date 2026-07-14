#include "mirror_shader.hpp"

#include "../parameter_list.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../math/vector3.hpp"

namespace org { namespace sunflow { namespace core { namespace shader {

MirrorShader::MirrorShader()
    : color_(1.0f, 1.0f, 1.0f) {}

MirrorShader::MirrorShader(const image::Color& color)
    : color_(color) {}

bool MirrorShader::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    color_ = pl.getColor("color", color_);
    return true;
}

ColorPtr MirrorShader::getRadiance(ShadingState& state) {
    if (!state.includeSpecularEnabled()) {
        return image::Color::black();
    }
    if (!state.getPoint() || !state.getNormal() || !state.getRay()) {
        return image::Color::black();
    }

    state.faceforward();
    float cos = state.getCosND();
    float scale = 2.0f * cos;
    auto reflection = std::make_shared<math::Vector3>(
        scale * state.getNormal()->x + state.getRay()->dx,
        scale * state.getNormal()->y + state.getRay()->dy,
        scale * state.getNormal()->z + state.getRay()->dz);
    auto reflectedRay = std::make_shared<Ray>(*state.getPoint(), *reflection);

    float oneMinusCos = 1.0f - cos;
    float oneMinusCos2 = oneMinusCos * oneMinusCos;
    float oneMinusCos5 = oneMinusCos2 * oneMinusCos2 * oneMinusCos;
    auto fresnel = image::Color::white();
    fresnel->sub(color_);
    fresnel->mul(oneMinusCos5);
    fresnel->add(color_);
    fresnel->mul(*state.traceReflection(reflectedRay, 0));
    return fresnel;
}

void MirrorShader::scatterPhoton(ShadingState& state, ColorPtr power) {
    float average = color_.getAverage();
    double rnd = state.getRandom(0, 0, 1);
    if (!power || rnd >= static_cast<double>(average) || average <= 0.0f ||
        !state.getPoint() || !state.getNormal() || !state.getRay()) {
        return;
    }

    state.faceforward();
    float cos = state.getCosND();
    power->mul(color_);
    power->mul(1.0f / average);

    float scale = 2.0f * cos;
    auto reflection = std::make_shared<math::Vector3>(
        scale * state.getNormal()->x + state.getRay()->dx,
        scale * state.getNormal()->y + state.getRay()->dy,
        scale * state.getNormal()->z + state.getRay()->dz);
    state.traceReflectionPhoton(std::make_shared<Ray>(*state.getPoint(), *reflection), std::move(power));
}

const image::Color& MirrorShader::color() const {
    return color_;
}

}}}}  // namespace org::sunflow::core::shader
