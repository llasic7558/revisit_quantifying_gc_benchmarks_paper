#include "shading_state.hpp"

#include "light_server.hpp"
#include "ray.hpp"
#include "../image/color.hpp"
#include "../math/vector3.hpp"

#include <utility>

namespace org { namespace sunflow { namespace core {

ColorPtr ShadingState::traceReflection(RayPtr ray, int i) {
    if (!server) {
        return image::Color::black();
    }
    return server->traceReflection(*this, std::move(ray), i);
}

ColorPtr ShadingState::traceRefraction(RayPtr ray, int i) {
    if (!server) {
        return image::Color::black();
    }
    if (ray && ng) {
        ray->ox -= 2.0f * bias * ng->x;
        ray->oy -= 2.0f * bias * ng->y;
        ray->oz -= 2.0f * bias * ng->z;
    }
    return server->traceRefraction(*this, std::move(ray), i);
}

ColorPtr ShadingState::traceShadow(RayPtr ray) {
    if (!server) {
        return image::Color::black();
    }
    return server->traceShadow(*this, std::move(ray));
}

ShadingStatePtr ShadingState::traceFinalGather(RayPtr ray, int i) {
    if (!server) {
        return {};
    }
    return server->traceFinalGather(*this, std::move(ray), i);
}

ColorPtr ShadingState::getGlobalRadiance() {
    if (!server) {
        return image::Color::black();
    }
    return server->getGlobalRadiance(*this);
}

ColorPtr ShadingState::getIrradiance(const image::Color& diffuse) {
    if (!server) {
        return image::Color::black();
    }
    return server->getIrradiance(*this, diffuse);
}

ColorPtr ShadingState::diffuse(const image::Color& diffuseColor) {
    auto out = image::Color::black();
    if (diffuseColor.isBlack()) {
        return out;
    }
    for (const auto& sample : lightSamples) {
        out->madd(sample.dot(*n), *sample.shadowDiffuse);
    }
    out->add(*getIrradiance(diffuseColor));
    out->mul(diffuseColor);
    out->mul(0.31830987f);
    return out;
}

void ShadingState::initLightSamples() {
    if (server) {
        server->initLightSamples(*this);
    }
}

void ShadingState::initCausticSamples() {
    if (server) {
        server->initCausticSamples(*this);
    }
}

void ShadingState::storePhoton(const math::Vector3& direction,
                               const image::Color& power,
                               const image::Color& diffuse) {
    if (map) {
        map->store(*this, direction, power, diffuse);
    }
}

void ShadingState::storePhoton(const math::Vector3& direction,
                               ColorPtr power,
                               const image::Color& diffuse) {
    if (map && power) {
        map->storeMutablePower(*this, direction, power, diffuse);
    }
}

void ShadingState::traceDiffusePhoton(RayPtr ray, ColorPtr power) {
    if (map && map->allowDiffuseBounced() && server) {
        server->traceDiffusePhoton(*this, std::move(ray), std::move(power));
    }
}

void ShadingState::traceReflectionPhoton(RayPtr ray, ColorPtr power) {
    if (map && map->allowReflectionBounced() && server) {
        server->traceReflectionPhoton(*this, std::move(ray), std::move(power));
    }
}

void ShadingState::traceRefractionPhoton(RayPtr ray, ColorPtr power) {
    if (map && map->allowRefractionBounced() && server) {
        if (ray && ng) {
            ray->ox -= 0.002f * ng->x;
            ray->oy -= 0.002f * ng->y;
            ray->oz -= 0.002f * ng->z;
        }
        server->traceRefractionPhoton(*this, std::move(ray), std::move(power));
    }
}

}}}  // namespace org::sunflow::core
