#include "diffuse_shader.hpp"

#include "../parameter_list.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../math/ortho_normal_basis.hpp"
#include "../../math/vector3.hpp"

#include <cmath>

namespace org { namespace sunflow { namespace core { namespace shader {

namespace {
}  // namespace

DiffuseShader::DiffuseShader()
    : diffuse_(1.0f, 1.0f, 1.0f) {}

DiffuseShader::DiffuseShader(const image::Color& diffuse)
    : diffuse_(diffuse) {}

bool DiffuseShader::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    diffuse_ = pl.getColor("diffuse", diffuse_);
    return true;
}

ColorPtr DiffuseShader::getRadiance(ShadingState& state) {
    state.faceforward();
    state.initLightSamples();
    state.initCausticSamples();
    return state.diffuse(diffuse_);
}

void DiffuseShader::scatterPhoton(ShadingState& state, ColorPtr power) {
    if (!power || !state.getNormal() || !state.getGeoNormal() || !state.getRay()) {
        return;
    }
    auto direction = state.getRay()->getDirection();
    if (math::Vector3::dot(*state.getNormal(), *direction) > 0.0f) {
        state.getNormal()->negate();
        state.getGeoNormal()->negate();
    }

    float average = diffuse_.getAverage();
    double rnd = state.getRandom(0, 0, 1);
    bool bounce = rnd < static_cast<double>(average) && average > 0.0f &&
                  state.getBasis() && state.getPoint();

    state.storePhoton(*direction, power, diffuse_);

    if (!bounce) {
        return;
    }

    power->mul(diffuse_);
    power->mul(1.0f / average);

    double phi = 2.0 * 3.14159265358979323846 * rnd / static_cast<double>(average);
    double randY = state.getRandom(0, 1, 1);
    float r = static_cast<float>(std::sqrt(randY));
    float z = static_cast<float>(std::sqrt(1.0 - randY));
    math::Vector3 local(static_cast<float>(std::cos(phi)) * r,
                        static_cast<float>(std::sin(phi)) * r,
                        z);
    auto world = state.getBasis()->transform(local, std::make_shared<math::Vector3>());
    state.traceDiffusePhoton(std::make_shared<Ray>(*state.getPoint(), *world), std::move(power));
}

bool DiffuseShader::storesPhotons() const {
    return true;
}

const image::Color& DiffuseShader::diffuse() const {
    return diffuse_;
}

}}}}  // namespace org::sunflow::core::shader
