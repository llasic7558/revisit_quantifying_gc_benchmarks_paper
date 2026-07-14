#include "benchmark_scene.hpp"
#include "core/light_server.hpp"
#include "core/intersection_state.hpp"
#include "core/parameter_list.hpp"
#include "core/primitive/sphere.hpp"
#include "core/ray.hpp"
#include "core/shader/diffuse_shader.hpp"
#include "core/shader/glass_shader.hpp"
#include "core/shader/mirror_shader.hpp"
#include "core/shading_state.hpp"
#include "render_object_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

bool closePoint(const org::sunflow::math::Point3& a,
                const org::sunflow::math::Point3& b,
                float eps = 1.0e-4f) {
    return close(a.x, b.x, eps) && close(a.y, b.y, eps) && close(a.z, b.z, eps);
}

bool closeVector(const org::sunflow::math::Vector3& a,
                 const org::sunflow::math::Vector3& b,
                 float eps = 1.0e-4f) {
    return close(a.x, b.x, eps) && close(a.y, b.y, eps) && close(a.z, b.z, eps);
}

bool closeColor(const org::sunflow::image::Color& a,
                const org::sunflow::image::Color& b,
                float eps = 1.0e-3f) {
    return close(a.getR(), b.getR(), eps) &&
           close(a.getG(), b.getG(), eps) &&
           close(a.getB(), b.getB(), eps);
}

class ConstantLight final : public org::sunflow::core::LightSource {
public:
    explicit ConstantLight(const org::sunflow::image::Color& radiance)
        : ConstantLight(radiance, 0.0f, 0.0f, -1.0f, 1.0f) {}

    ConstantLight(const org::sunflow::image::Color& radiance,
                  float directionX,
                  float directionY,
                  float directionZ,
                  float distance)
        : radiance_(radiance),
          directionX_(directionX),
          directionY_(directionY),
          directionZ_(directionZ),
          distance_(distance) {}

    bool update(org::sunflow::core::ParameterList& pl,
                org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }

    int getNumSamples() const override {
        return 1;
    }

    void getSamples(org::sunflow::core::ShadingState& state) override {
        org::sunflow::core::LightSample sample;
        auto point = state.getPoint();
        if (!point) {
            return;
        }
        org::sunflow::math::Point3 target(point->x + directionX_ * distance_,
                                          point->y + directionY_ * distance_,
                                          point->z + directionZ_ * distance_);
        auto shadowRay = std::make_shared<org::sunflow::core::Ray>(*point, target);
        sample.setShadowRay(shadowRay);
        sample.dotNL = state.getNormal()
            ? sample.dot(state.getNormal()->x, state.getNormal()->y, state.getNormal()->z)
            : 1.0f;
        sample.setRadiance(radiance_, radiance_);
        sample.traceShadow(state);
        state.addSample(sample);
    }

    org::sunflow::image::Color getPower() const override {
        return radiance_;
    }

private:
    org::sunflow::image::Color radiance_;
    float directionX_;
    float directionY_;
    float directionZ_;
    float distance_;
};

class PhotonBeamLight final : public org::sunflow::core::LightSource {
public:
    bool update(org::sunflow::core::ParameterList& pl,
                org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }

    org::sunflow::image::Color getPower() const override {
        return org::sunflow::image::Color(1.0f);
    }

    void getPhoton(double randX1,
                   double randY1,
                   double randX2,
                   double randY2,
                   org::sunflow::math::Point3& point,
                   org::sunflow::math::Vector3& direction,
                   org::sunflow::image::Color& power) const override {
        (void) randX1;
        (void) randY1;
        (void) randX2;
        (void) randY2;
        point.set(0.0f, 0.0f, -3.0f);
        direction.set(0.0f, 0.0f, 1.0f);
        power.set(1.0f, 1.0f, 1.0f);
    }
};

class CountingPhotonStore final : public org::sunflow::core::PhotonStore {
public:
    int stored = 0;
    org::sunflow::image::Color lastPower;
    org::sunflow::image::Color lastDiffuse;
    org::sunflow::image::Color firstPower;
    org::sunflow::image::Color firstDiffuse;
    bool sawFirst = false;

    int numEmit() const override {
        return 1;
    }

    void store(org::sunflow::core::ShadingState& state,
               const org::sunflow::math::Vector3& direction,
               const org::sunflow::image::Color& power,
               const org::sunflow::image::Color& diffuse) override {
        (void) state;
        (void) direction;
        if (!sawFirst) {
            firstPower.set(power);
            firstDiffuse.set(diffuse);
            sawFirst = true;
        }
        ++stored;
        lastPower.set(power);
        lastDiffuse.set(diffuse);
    }
};

struct RecordedVPL {
    org::sunflow::math::Point3 point;
    org::sunflow::math::Vector3 normal;
    org::sunflow::image::Color power;
};

class RecordingPhotonStore final : public org::sunflow::core::PhotonStore {
public:
    explicit RecordingPhotonStore(int photons) : lights(), photons_(photons) {}

    int numEmit() const override {
        return photons_;
    }

    void store(org::sunflow::core::ShadingState& state,
               const org::sunflow::math::Vector3& direction,
               const org::sunflow::image::Color& power,
               const org::sunflow::image::Color& diffuse) override {
        (void) direction;
        (void) diffuse;
        state.faceforward();
        if (!state.getPoint() || !state.getNormal()) {
            return;
        }
        lights.push_back({*state.getPoint(), *state.getNormal(), power});
    }

    std::vector<RecordedVPL> lights;

private:
    int photons_;
};

class DirectionProbeLight final : public org::sunflow::core::LightSource {
public:
    explicit DirectionProbeLight(float power) : power_(power) {}

    bool update(org::sunflow::core::ParameterList& pl,
                org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }

    org::sunflow::image::Color getPower() const override {
        return org::sunflow::image::Color(power_);
    }

    void getPhoton(double randX1,
                   double randY1,
                   double randX2,
                   double randY2,
                   org::sunflow::math::Point3& point,
                   org::sunflow::math::Vector3& direction,
                   org::sunflow::image::Color& power) const override {
        (void) randY1;
        (void) randX2;
        (void) randY2;
        point.set(0.0f, 0.0f, -3.0f);
        direction.set(0.0f, static_cast<float>(randX1) * 0.1f, 1.0f);
        power.set(1.0f, 1.0f, 1.0f);
    }

private:
    float power_;
};

class DirectionCapturePhotonStore final : public org::sunflow::core::PhotonStore {
public:
    int numEmit() const override {
        return 1;
    }

    void store(org::sunflow::core::ShadingState& state,
               const org::sunflow::math::Vector3& direction,
               const org::sunflow::image::Color& power,
               const org::sunflow::image::Color& diffuse) override {
        (void) state;
        (void) power;
        (void) diffuse;
        recordedDirection = direction;
        sawPhoton = true;
    }

    org::sunflow::math::Vector3 recordedDirection;
    bool sawPhoton = false;
};

void requireVplClose(const RecordedVPL& actual, const RecordedVPL& expected, const char* message) {
    require(closePoint(actual.point, expected.point), message);
    require(closeVector(actual.normal, expected.normal), message);
    require(closeColor(actual.power, expected.power), message);
}

}  // namespace

int main() {
    org::sunflow::core::shader::DiffuseShader shader;
    org::sunflow::core::ParameterList shaderParams;
    shaderParams.addColor("diffuse", org::sunflow::image::Color(0.25f, 0.5f, 0.75f));
    require(shader.update(shaderParams, nullptr), "DiffuseShader update");
    require(close(shader.diffuse().getR(), 0.25f), "DiffuseShader diffuse r");
    require(close(shader.diffuse().getG(), 0.5f), "DiffuseShader diffuse g");
    require(close(shader.diffuse().getB(), 0.75f), "DiffuseShader diffuse b");

    auto sphere = std::make_shared<org::sunflow::core::primitive::Sphere>();
    auto geometry = std::make_shared<org::sunflow::core::Geometry>(sphere);
    org::sunflow::core::ParameterList geometryParams;
    require(geometry->update(geometryParams, nullptr), "Sphere geometry update");

    auto instance = std::make_shared<org::sunflow::core::Instance>();
    instance->setGeometry(geometry);
    instance->addShader(std::make_shared<org::sunflow::core::shader::DiffuseShader>(
        org::sunflow::image::Color(0.25f, 0.5f, 0.75f)));

    org::sunflow::core::Scene scene;
    scene.setInstanceLists({instance}, {});

    org::sunflow::core::LightServer server;
    org::sunflow::core::IntersectionState istate;
    auto hitRay = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto state = server.getRadiance(scene, hitRay, istate, 0.5f, 0.5f, 7);
    require(state != nullptr, "LightServer hit returns state");
    require(state->getResult() != nullptr, "LightServer hit has result");
    require(state->getResult()->isBlack(), "LightServer result black without lights or GI");
    require(state->getShader() != nullptr, "LightServer state shader set");
    require(state->getNormal() != nullptr, "LightServer state normal set");
    require(close(state->getCosND(), 1.0f), "LightServer state cosND");
    require(state->getLightSamples().empty(), "LightServer state has no samples without lights");

    auto reflectionProbe = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto reflectedFromPrimary = server.traceReflection(*state, reflectionProbe, 0);
    require(reflectedFromPrimary != nullptr, "LightServer reflection traces before diffuse bounce");
    state->diffuseDepth = 1;
    auto blockedReflection = server.traceReflection(
        *state,
        std::make_shared<org::sunflow::core::Ray>(0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f),
        0);
    auto blockedRefraction = server.traceRefraction(
        *state,
        std::make_shared<org::sunflow::core::Ray>(0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f),
        0);
    require(blockedReflection->isBlack(), "LightServer blocks reflection after diffuse bounce");
    require(blockedRefraction->isBlack(), "LightServer blocks refraction after diffuse bounce");
    state->diffuseDepth = 0;

    org::sunflow::core::Scene photonScene;
    photonScene.setInstanceLists({instance}, {});
    photonScene.setLightList({std::make_shared<PhotonBeamLight>()});
    CountingPhotonStore photonStore;
    require(server.calculatePhotons(photonScene, photonStore, 0), "LightServer calculates photons");
    require(photonStore.stored >= 1, "LightServer stores diffuse photon");
    require(close(photonStore.firstPower.getR(), 1.0f), "PhotonStore power scaled");
    require(close(photonStore.firstDiffuse.getR(), 0.25f), "PhotonStore diffuse r");

    org::sunflow::core::Scene histogramScene;
    histogramScene.setInstanceLists({instance}, {});
    histogramScene.setLightList({
        std::make_shared<DirectionProbeLight>(0.0f),
        std::make_shared<DirectionProbeLight>(1.0f),
    });
    DirectionCapturePhotonStore directionStore;
    require(server.calculatePhotons(histogramScene, directionStore, 0),
            "LightServer selects second histogram bucket");
    require(directionStore.sawPhoton, "Histogram probe stores photon");
    require(directionStore.recordedDirection.y < 0.0f,
            "LightServer preserves Java histogram remap for later light buckets");

    auto benchmark = org::sunflow::benchmark::buildBenchmarkRenderScene(32, 1);
    require(benchmark.scene.lightCount() == 2, "Benchmark scene registers per-triangle light sources");
    RecordingPhotonStore vplSeed0(90);
    org::sunflow::core::LightServer vplServer;
    vplServer.update(benchmark.description.options);
    require(vplServer.calculatePhotons(benchmark.scene, vplSeed0, 0),
            "LightServer calculates benchmark VPL photons seed 0");
    require(vplSeed0.lights.size() == 132, "LightServer stores expected benchmark VPLs seed 0");
    RecordingPhotonStore vplSeed0Repeat(90);
    require(vplServer.calculatePhotons(benchmark.scene, vplSeed0Repeat, 0),
            "LightServer repeats benchmark VPL photons seed 0");
    require(vplSeed0Repeat.lights.size() == vplSeed0.lights.size(),
            "Benchmark VPL seed 0 count repeatable");
    RecordingPhotonStore vplSeed90(90);
    require(vplServer.calculatePhotons(benchmark.scene, vplSeed90, 90),
            "LightServer calculates benchmark VPL photons seed 90");
    require(vplSeed90.lights.size() == 146, "LightServer stores expected benchmark VPLs seed 90");
    for (std::size_t k = 0; k < vplSeed0.lights.size(); ++k) {
        requireVplClose(vplSeed0.lights[k], vplSeed0Repeat.lights[k],
                        "Benchmark VPL seed 0 repeatability");
    }
    RecordingPhotonStore vplSeed90Repeat(90);
    require(vplServer.calculatePhotons(benchmark.scene, vplSeed90Repeat, 90),
            "LightServer repeats benchmark VPL photons seed 90");
    require(vplSeed90Repeat.lights.size() == vplSeed90.lights.size(),
            "Benchmark VPL seed 90 count repeatable");
    for (std::size_t k = 0; k < vplSeed90.lights.size(); ++k) {
        requireVplClose(vplSeed90.lights[k], vplSeed90Repeat.lights[k],
                        "Benchmark VPL seed 90 repeatability");
    }
    bool sawDifferentSeed = vplSeed0.lights.size() != vplSeed90.lights.size();
    for (std::size_t k = 0;
         !sawDifferentSeed && k < vplSeed0.lights.size() && k < vplSeed90.lights.size();
         ++k) {
        sawDifferentSeed = !closePoint(vplSeed0.lights[k].point, vplSeed90.lights[k].point) ||
                           !closeVector(vplSeed0.lights[k].normal, vplSeed90.lights[k].normal);
    }
    require(sawDifferentSeed, "Benchmark VPL seeds produce distinct photon sets");

    scene.setLightList({std::make_shared<ConstantLight>(
        org::sunflow::image::Color(2.0f, 3.0f, 4.0f))});
    auto litRay = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto lit = server.getRadiance(scene, litRay, istate, 0.5f, 0.5f, 9);
    require(lit != nullptr, "LightServer lit hit returns state");
    require(lit->getLightSamples().size() == 1, "LightServer adds light sample");
    require(close(lit->getResult()->getR(), 0.5f * 0.31830987334251404f), "DiffuseShader sampled result r");
    require(close(lit->getResult()->getG(), 1.5f * 0.31830987334251404f), "DiffuseShader sampled result g");
    require(close(lit->getResult()->getB(), 3.0f * 0.31830987334251404f), "DiffuseShader sampled result b");

    auto gatherState = org::sunflow::core::ShadingState::createFinalGatherState(lit.get(), litRay, 0);
    gatherState->setPoint(std::make_shared<org::sunflow::math::Point3>(*lit->getPoint()));
    gatherState->setNormal(std::make_shared<org::sunflow::math::Vector3>(*lit->getNormal()));
    gatherState->setGeoNormal(std::make_shared<org::sunflow::math::Vector3>(*lit->getGeoNormal()));
    server.initLightSamples(*gatherState);
    require(gatherState->getLightSamples().size() == 1,
            "LightServer keeps direct light samples on final gather states");

    auto blockerGeometry = std::make_shared<org::sunflow::core::Geometry>(
        std::make_shared<org::sunflow::core::primitive::Sphere>());
    org::sunflow::core::ParameterList blockerParams;
    require(blockerGeometry->update(blockerParams, nullptr), "Blocker geometry update");
    auto blocker = std::make_shared<org::sunflow::core::Instance>();
    blocker->setGeometry(blockerGeometry);
    blocker->setTransform(*org::sunflow::math::Matrix4::translation(0.5f, 0.0f, -1.0f)
                               ->multiply(*org::sunflow::math::Matrix4::scale(0.25f)));
    blocker->addShader(std::make_shared<org::sunflow::core::shader::DiffuseShader>(
        org::sunflow::image::Color(0.1f, 0.1f, 0.1f)));
    org::sunflow::core::Scene shadowScene;
    shadowScene.setInstanceLists({instance, blocker}, {});
    shadowScene.setLightList({std::make_shared<ConstantLight>(
        org::sunflow::image::Color(2.0f, 3.0f, 4.0f), 1.0f, 0.0f, 0.0f, 1.0f)});
    org::sunflow::core::IntersectionState shadowIstate;
    auto shadowRay = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto shadowed = server.getRadiance(shadowScene, shadowRay, shadowIstate, 0.5f, 0.5f, 12);
    require(shadowed != nullptr, "LightServer shadowed hit returns state");
    require(shadowed->getLightSamples().size() == 1, "LightServer keeps shadow sample record");
    require(shadowed->getLightSamples().front().isValid(), "LightServer keeps shadowed sample valid");
    require(close(shadowed->getLightSamples().front().diffuseR, 0.0f), "LightServer shadows sample diffuse r");
    require(shadowed->getResult()->isBlack(), "DiffuseShader ignores shadowed sample");

    org::sunflow::core::shader::MirrorShader mirror;
    org::sunflow::core::ParameterList mirrorParams;
    mirrorParams.addColor("color", org::sunflow::image::Color(0.8f, 0.7f, 0.6f));
    require(mirror.update(mirrorParams, nullptr), "MirrorShader update");
    require(close(mirror.color().getR(), 0.8f), "MirrorShader color r");

    lit->includeSpecular = false;
    auto suppressed = mirror.getRadiance(*lit);
    require(suppressed != nullptr, "MirrorShader suppressed result");
    require(suppressed->isBlack(), "MirrorShader suppresses when specular disabled");
    lit->includeSpecular = true;

    auto mirrorInstance = std::make_shared<org::sunflow::core::Instance>();
    mirrorInstance->setGeometry(geometry);
    mirrorInstance->addShader(std::make_shared<org::sunflow::core::shader::MirrorShader>(
        org::sunflow::image::Color(0.8f, 0.7f, 0.6f)));
    org::sunflow::core::Scene mirrorScene;
    mirrorScene.setInstanceLists({mirrorInstance}, {});
    org::sunflow::core::IntersectionState mirrorIstate;
    auto mirrorRay = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto mirrored = server.getRadiance(mirrorScene, mirrorRay, mirrorIstate, 0.5f, 0.5f, 10);
    require(mirrored != nullptr, "MirrorShader hit returns state");
    require(mirrored->getResult() != nullptr, "MirrorShader hit has result");
    require(mirrored->getResult()->isBlack(), "MirrorShader reflection miss returns black");

    org::sunflow::core::shader::GlassShader glass;
    org::sunflow::core::ParameterList glassParams;
    glassParams.addFloat("eta", 1.6f);
    glassParams.addColor("color", org::sunflow::image::Color(0.9f, 0.95f, 1.0f));
    glassParams.addFloat("absorbtion.distance", 3.0f);
    glassParams.addColor("absorbtion.color", org::sunflow::image::Color(0.7f, 0.8f, 0.9f));
    require(glass.update(glassParams, nullptr), "GlassShader update");
    require(close(glass.eta(), 1.6f), "GlassShader eta");
    require(close(glass.color().getR(), 0.9f), "GlassShader color r");
    require(close(glass.absorbtionDistance(), 3.0f), "GlassShader absorbtion distance");
    require(glass.f0() > 0.05f && glass.f0() < 0.06f, "GlassShader f0");

    lit->includeSpecular = false;
    auto glassSuppressed = glass.getRadiance(*lit);
    require(glassSuppressed != nullptr, "GlassShader suppressed result");
    require(glassSuppressed->isBlack(), "GlassShader suppresses when specular disabled");
    lit->includeSpecular = true;

    auto glassInstance = std::make_shared<org::sunflow::core::Instance>();
    glassInstance->setGeometry(geometry);
    glassInstance->addShader(std::make_shared<org::sunflow::core::shader::GlassShader>());
    org::sunflow::core::Scene glassScene;
    glassScene.setInstanceLists({glassInstance}, {});
    org::sunflow::core::IntersectionState glassIstate;
    auto glassRay = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto glassState = server.getRadiance(glassScene, glassRay, glassIstate, 0.5f, 0.5f, 11);
    require(glassState != nullptr, "GlassShader hit returns state");
    require(glassState->getResult() != nullptr, "GlassShader hit has result");
    require(glassState->getResult()->isBlack(), "GlassShader traced miss/depth returns black");

    auto missRay = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 3.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    auto miss = server.getRadiance(scene, missRay, istate, 0.5f, 0.5f, 8);
    require(miss == nullptr, "LightServer miss returns null");

    return 0;
}
