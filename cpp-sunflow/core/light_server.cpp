#include "light_server.hpp"

#include "gi/instant_gi.hpp"
#include "intersection_state.hpp"
#include "options.hpp"
#include "ray.hpp"
#include "shading_state.hpp"
#include "../math/point3.hpp"
#include "../math/qmc.hpp"
#include "../math/vector3.hpp"
#include "../render_object_map.hpp"

#include <algorithm>
#include <vector>

namespace org { namespace sunflow { namespace core {

LightServer::LightServer()
    : currentScene_(nullptr), giEngine_(), maxDiffuseDepth_(1),
      maxReflectionDepth_(2), maxRefractionDepth_(2), giInitialized_(false), giInitMutex_() {}

void LightServer::update(Options& options) {
    std::lock_guard<std::mutex> lock(giInitMutex_);
    maxDiffuseDepth_ = options.getInt("depths.diffuse", maxDiffuseDepth_);
    maxReflectionDepth_ = options.getInt("depths.reflection", maxReflectionDepth_);
    maxRefractionDepth_ = options.getInt("depths.refraction", maxRefractionDepth_);
    std::string giEngine = options.getString("gi.engine", "");
    if (giEngine == "igi") {
        giEngine_ = std::make_unique<gi::InstantGI>(options);
        giInitialized_ = false;
    } else {
        giEngine_.reset();
        giInitialized_ = false;
    }
}

ShadingStatePtr LightServer::getRadiance(Scene& scene,
                                         RayPtr ray,
                                         IntersectionState& istate,
                                         float rx,
                                         float ry,
                                         int instance) {
    currentScene_ = &scene;
    if (giEngine_) {
        std::lock_guard<std::mutex> lock(giInitMutex_);
        if (!giInitialized_) {
            giInitialized_ = giEngine_->init(scene, *this);
        }
    }
    return shadeRay(scene, std::move(ray), istate, nullptr, instance, 0, rx, ry, instance);
}

ColorPtr LightServer::traceReflection(ShadingState& previous, RayPtr ray, int i) {
    if (!currentScene_ || !ray ||
        previous.getReflectionDepth() >= maxReflectionDepth_ ||
        previous.getDiffuseDepth() > 0) {
        return image::Color::black();
    }

    IntersectionState fallback;
    IntersectionState& istate = previous.istate ? *previous.istate : fallback;
    ShadingStatePtr state = shadeRay(*currentScene_, std::move(ray), istate,
                                     &previous, i, 1, previous.rx, previous.ry, previous.i);
    if (!state || !state->getResult()) {
        return image::Color::black();
    }
    return state->getResult()->copy();
}

ColorPtr LightServer::traceRefraction(ShadingState& previous, RayPtr ray, int i) {
    if (!currentScene_ || !ray ||
        previous.getRefractionDepth() >= maxRefractionDepth_ ||
        previous.getDiffuseDepth() > 0) {
        return image::Color::black();
    }

    IntersectionState fallback;
    IntersectionState& istate = previous.istate ? *previous.istate : fallback;
    ShadingStatePtr state = shadeRay(*currentScene_, std::move(ray), istate,
                                     &previous, i, 2, previous.rx, previous.ry, previous.i);
    if (!state || !state->getResult()) {
        return image::Color::black();
    }
    return state->getResult()->copy();
}

ColorPtr LightServer::traceShadow(ShadingState& previous, RayPtr ray) {
    if (!currentScene_ || !ray) {
        return image::Color::black();
    }
    IntersectionState fallback;
    IntersectionState& shadowState = previous.istate ? *previous.istate : fallback;
    currentScene_->intersect(*ray, shadowState);
    return shadowState.hit() ? image::Color::white() : image::Color::black();
}

ColorPtr LightServer::getGlobalRadiance(ShadingState& state) {
    if (!giEngine_) {
        return image::Color::black();
    }
    return giEngine_->getGlobalRadiance(state);
}

ColorPtr LightServer::getIrradiance(ShadingState& state, const image::Color& diffuse) {
    if (!giEngine_ || state.getDiffuseDepth() >= maxDiffuseDepth_) {
        return image::Color::black();
    }
    return giEngine_->getIrradiance(state, diffuse);
}

ShadingStatePtr LightServer::traceFinalGather(ShadingState& previous, RayPtr ray, int i) {
    if (!currentScene_ || !ray || previous.getDiffuseDepth() >= maxDiffuseDepth_) {
        return {};
    }

    IntersectionState fallback;
    IntersectionState* istate = previous.istate ? previous.istate : &fallback;
    currentScene_->intersect(*ray, *istate);
    if (!istate->hit()) {
        return {};
    }

    auto state = ShadingState::createFinalGatherState(&previous, ray, i);
    return state;
}

void LightServer::initLightSamples(ShadingState& state) {
    if (!currentScene_) {
        return;
    }
    state.clearLightSamples();
    for (const auto& light : currentScene_->getLightList()) {
        if (light) {
            light->getSamples(state);
        }
    }
}

void LightServer::initCausticSamples(ShadingState& state) {
    (void) state;
}

bool LightServer::calculatePhotons(Scene& scene, PhotonStore& store, int seed) {
    currentScene_ = &scene;
    const auto& lights = scene.getLightList();
    if (lights.empty()) {
        return false;
    }

    std::vector<float> histogram;
    histogram.reserve(lights.size());
    float totalPower = 0.0f;
    for (const auto& light : lights) {
        if (light) {
            totalPower += std::max(0.0f, light->getPower().getLuminance());
        }
        histogram.push_back(totalPower);
    }

    int photons = store.numEmit();
    if (photons <= 0 || totalPower <= 0.0f) {
        return false;
    }

    float scale = 1.0f / static_cast<float>(photons);
    IntersectionState istate;
    for (int i = 0; i < photons; ++i) {
        int qmcIndex = i + seed;
        double pick = math::QMC::halton(0, qmcIndex) *
                      static_cast<double>(histogram.back());
        std::size_t lightIndex = 0;
        while (lightIndex < histogram.size() && pick >= histogram[lightIndex]) {
            ++lightIndex;
        }
        if (lightIndex >= histogram.size() || !lights[lightIndex]) {
            continue;
        }

        double randX1 = 0.0;
        if (lightIndex == 0) {
            randX1 = pick / static_cast<double>(histogram[0]);
        } else {
            randX1 = (pick - static_cast<double>(histogram[lightIndex])) /
                     static_cast<double>(histogram[lightIndex] - histogram[lightIndex - 1]);
        }

        math::Point3 origin;
        math::Vector3 direction;
        image::Color emittedPower;
        lights[lightIndex]->getPhoton(randX1,
                                      math::QMC::halton(1, qmcIndex),
                                      math::QMC::halton(2, qmcIndex),
                                      math::QMC::halton(3, qmcIndex),
                                      origin,
                                      direction,
                                      emittedPower);
        auto power = std::make_shared<image::Color>(emittedPower);
        power->mul(scale);

        auto ray = std::make_shared<Ray>(origin, direction);
        istate.reset();
        scene.intersect(*ray, istate);
        if (!istate.hit()) {
            continue;
        }
        auto state = ShadingState::createPhotonState(ray, &istate, qmcIndex, &store, this);
        shadePhoton(*state, power);
    }

    store.init();
    return true;
}

void LightServer::shadePhoton(ShadingState& state, ColorPtr power) {
    if (state.instance) {
        state.instance->prepareShadingState(state);
    }
    Shader* shader = state.getShader();
    if (shader && power) {
        shader->scatterPhoton(state, std::move(power));
    }
}

void LightServer::traceDiffusePhoton(ShadingState& previous, RayPtr ray, ColorPtr power) {
    if (!currentScene_ || !ray || previous.getDiffuseDepth() >= maxDiffuseDepth_) {
        return;
    }
    IntersectionState fallback;
    IntersectionState* istate = previous.istate ? previous.istate : &fallback;
    currentScene_->intersect(*ray, *istate);
    if (!istate->hit()) {
        return;
    }
    auto state = ShadingState::createDiffuseBounceState(&previous, ray, 0);
    shadePhoton(*state, std::move(power));
}

void LightServer::traceReflectionPhoton(ShadingState& previous, RayPtr ray, ColorPtr power) {
    if (!currentScene_ || !ray || previous.getReflectionDepth() >= maxReflectionDepth_) {
        return;
    }
    IntersectionState fallback;
    IntersectionState* istate = previous.istate ? previous.istate : &fallback;
    currentScene_->intersect(*ray, *istate);
    if (!istate->hit()) {
        return;
    }
    auto state = ShadingState::createReflectionBounceState(&previous, ray, 0);
    shadePhoton(*state, std::move(power));
}

void LightServer::traceRefractionPhoton(ShadingState& previous, RayPtr ray, ColorPtr power) {
    if (!currentScene_ || !ray || previous.getRefractionDepth() >= maxRefractionDepth_) {
        return;
    }
    IntersectionState fallback;
    IntersectionState* istate = previous.istate ? previous.istate : &fallback;
    currentScene_->intersect(*ray, *istate);
    if (!istate->hit()) {
        return;
    }
    auto state = ShadingState::createRefractionBounceState(&previous, ray, 0);
    shadePhoton(*state, std::move(power));
}

ShadingStatePtr LightServer::shadeRay(Scene& scene,
                                      RayPtr ray,
                                      IntersectionState& istate,
                                      ShadingState* previous,
                                      int bounceIndex,
                                      int bounceKind,
                                      float rx,
                                      float ry,
                                      int instance) {
    if (!ray) {
        return {};
    }

    istate.reset();
    scene.intersect(*ray, istate);
    if (!istate.hit()) {
        return {};
    }

    ShadingStatePtr state;
    if (!previous) {
        state = ShadingState::createState(&istate, rx, ry, ray, instance, this);
    } else if (bounceKind == 1) {
        state = ShadingState::createReflectionBounceState(previous, ray, bounceIndex);
    } else if (bounceKind == 2) {
        state = ShadingState::createRefractionBounceState(previous, ray, bounceIndex);
    } else {
        state = ShadingState::createState(&istate, rx, ry, ray, instance, this);
    }
    if (state->instance) {
        state->instance->prepareShadingState(*state);
    }
    if (state->getShader()) {
        state->setResult(state->getShader()->getRadiance(*state));
    }
    if (!state->getResult()) {
        state->setResult(image::Color::black());
    }
    return state;
}

void LightServer::applyShadowFiltering(Scene& scene, ShadingState& state) {
    auto point = state.getPoint();
    if (!point) {
        return;
    }

    for (auto& sample : state.mutableLightSamples()) {
        if (!sample.isValid() || sample.distance <= Ray::EPSILON) {
            continue;
        }

        math::Point3 target(point->x + sample.directionX * sample.distance,
                            point->y + sample.directionY * sample.distance,
                            point->z + sample.directionZ * sample.distance);
        Ray shadowRay(*point, target);
        IntersectionState shadowState;
        scene.intersect(shadowRay, shadowState);
        if (shadowState.hit()) {
            sample.valid = false;
            sample.diffuseR = 0.0f;
            sample.diffuseG = 0.0f;
            sample.diffuseB = 0.0f;
            sample.specularR = 0.0f;
            sample.specularG = 0.0f;
            sample.specularB = 0.0f;
        }
    }
}

}}}  // namespace org::sunflow::core
