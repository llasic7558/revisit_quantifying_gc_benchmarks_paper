#include "glass_shader.hpp"

#include "../parameter_list.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../math/vector3.hpp"

#include <cmath>

namespace org { namespace sunflow { namespace core { namespace shader {

GlassShader::GlassShader()
    : eta_(1.3f),
      f0_(0.0f),
      color_(1.0f, 1.0f, 1.0f),
      absorbtionDistance_(0.0f),
      absorbtionColor_(0.5f, 0.5f, 0.5f) {
    float f = (1.0f - eta_) / (1.0f + eta_);
    f0_ = f * f;
}

bool GlassShader::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    color_ = pl.getColor("color", color_);
    eta_ = pl.getFloat("eta", eta_);
    float f = (1.0f - eta_) / (1.0f + eta_);
    f0_ = f * f;
    absorbtionDistance_ = pl.getFloat("absorbtion.distance", absorbtionDistance_);
    absorbtionColor_ = pl.getColor("absorbtion.color", absorbtionColor_);
    return true;
}

ColorPtr GlassShader::getRadiance(ShadingState& state) {
    if (!state.includeSpecularEnabled()) {
        return image::Color::black();
    }
    if (!state.getPoint() || !state.getNormal() || !state.getRay()) {
        return image::Color::black();
    }

    auto reflection = std::make_shared<math::Vector3>();
    auto refraction = std::make_shared<math::Vector3>();

    state.faceforward();
    float cos = state.getCosND();
    bool behind = state.isBehind();
    float neta = behind ? eta_ : 1.0f / eta_;

    float reflectionScale = 2.0f * cos;
    reflection->x = reflectionScale * state.getNormal()->x + state.getRay()->dx;
    reflection->y = reflectionScale * state.getNormal()->y + state.getRay()->dy;
    reflection->z = reflectionScale * state.getNormal()->z + state.getRay()->dz;

    float arg = 1.0f - (neta * neta) * (1.0f - cos * cos);
    bool internal = arg < 0.0f;
    if (internal) {
        refraction->set(0.0f, 0.0f, 0.0f);
    } else {
        float scale = neta * cos - std::sqrt(arg);
        refraction->x = neta * state.getRay()->dx + scale * state.getNormal()->x;
        refraction->y = neta * state.getRay()->dy + scale * state.getNormal()->y;
        refraction->z = neta * state.getRay()->dz + scale * state.getNormal()->z;
    }

    float cosTheta1 = math::Vector3::dot(*state.getNormal(), *reflection);
    float cosTheta2 = -math::Vector3::dot(*state.getNormal(), *refraction);
    float pPara = (cosTheta1 - eta_ * cosTheta2) / (cosTheta1 + eta_ * cosTheta2);
    float pPerp = (eta_ * cosTheta1 - cosTheta2) / (eta_ * cosTheta1 + cosTheta2);
    float kr = 0.5f * (pPara * pPara + pPerp * pPerp);
    float kt = 1.0f - kr;

    ColorPtr absorbtion;
    if (behind && absorbtionDistance_ > 0.0f) {
        absorbtion = image::Color::mul(-state.getRay()->getMax() / absorbtionDistance_,
                                       *absorbtionColor_.copy()->opposite().copy());
        absorbtion->exp();
        if (absorbtion->isBlack()) {
            return image::Color::black();
        }
    }

    auto result = image::Color::black();
    if (!internal) {
        result->madd(kt, *state.traceRefraction(
            std::make_shared<Ray>(*state.getPoint(), *refraction), 0));
        result->mul(color_);
    }
    if (!behind || internal) {
        auto reflected = image::Color::mul(kr, *state.traceReflection(
            std::make_shared<Ray>(*state.getPoint(), *reflection), 0));
        reflected->mul(color_);
        result->add(*reflected);
    }
    if (absorbtion) {
        result->mul(*absorbtion);
    }
    return result;
}

void GlassShader::scatterPhoton(ShadingState& state, ColorPtr power) {
    if (!power || !state.getPoint() || !state.getNormal() || !state.getRay()) {
        return;
    }

    auto refractiveColor = image::Color::mul(1.0f - f0_, color_);
    auto reflectiveColor = image::Color::mul(f0_, color_);
    float reflectiveAverage = reflectiveColor->getAverage();
    float refractiveAverage = refractiveColor->getAverage();
    double rnd = state.getRandom(0, 0, 1);

    if (rnd < static_cast<double>(reflectiveAverage)) {
        if (reflectiveAverage <= 0.0f) {
            return;
        }
        state.faceforward();
        if (state.isBehind()) {
            return;
        }
        float cos = state.getCosND();
        power->mul(*reflectiveColor);
        power->mul(1.0f / reflectiveAverage);
        float scale = 2.0f * cos;
        auto reflection = std::make_shared<math::Vector3>(
            scale * state.getNormal()->x + state.getRay()->dx,
            scale * state.getNormal()->y + state.getRay()->dy,
            scale * state.getNormal()->z + state.getRay()->dz);
        state.traceReflectionPhoton(std::make_shared<Ray>(*state.getPoint(), *reflection), std::move(power));
        return;
    }

    if (rnd >= static_cast<double>(reflectiveAverage + refractiveAverage) ||
        refractiveAverage <= 0.0f) {
        return;
    }

    state.faceforward();
    float cos = state.getCosND();
    bool behind = state.isBehind();
    float neta = behind ? eta_ : 1.0f / eta_;
    power->mul(*refractiveColor);
    power->mul(1.0f / refractiveAverage);
    if (behind && absorbtionDistance_ > 0.0f) {
        auto absorbtion = image::Color::mul(-state.getRay()->getMax() / absorbtionDistance_,
                                           *absorbtionColor_.copy()->opposite().copy());
        absorbtion->exp();
        power->mul(*absorbtion);
    }

    float arg = 1.0f - (neta * neta) * (1.0f - cos * cos);
    if (arg < 0.0f) {
        float scale = 2.0f * cos;
        auto reflection = std::make_shared<math::Vector3>(
            scale * state.getNormal()->x + state.getRay()->dx,
            scale * state.getNormal()->y + state.getRay()->dy,
            scale * state.getNormal()->z + state.getRay()->dz);
        state.traceReflectionPhoton(std::make_shared<Ray>(*state.getPoint(), *reflection), std::move(power));
        return;
    }

    float refractionScale = neta * cos - std::sqrt(arg);
    auto refraction = std::make_shared<math::Vector3>(
        neta * state.getRay()->dx + refractionScale * state.getNormal()->x,
        neta * state.getRay()->dy + refractionScale * state.getNormal()->y,
        neta * state.getRay()->dz + refractionScale * state.getNormal()->z);
    state.traceRefractionPhoton(std::make_shared<Ray>(*state.getPoint(), *refraction), std::move(power));
}

float GlassShader::eta() const {
    return eta_;
}

float GlassShader::f0() const {
    return f0_;
}

const image::Color& GlassShader::color() const {
    return color_;
}

float GlassShader::absorbtionDistance() const {
    return absorbtionDistance_;
}

const image::Color& GlassShader::absorbtionColor() const {
    return absorbtionColor_;
}

}}}}  // namespace org::sunflow::core::shader
