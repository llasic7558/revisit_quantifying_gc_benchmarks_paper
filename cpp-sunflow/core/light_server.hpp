#ifndef CPP_SUNFLOW_CORE_LIGHT_SERVER_HPP
#define CPP_SUNFLOW_CORE_LIGHT_SERVER_HPP

#include "gi/gi_engine.hpp"
#include "../sunflow_types.hpp"

#include <memory>
#include <mutex>

namespace org { namespace sunflow { namespace core {

class IntersectionState;
class Options;
class Ray;
class Scene;
class ShadingState;
class PhotonStore;

class LightServer {
public:
    LightServer();

    void update(Options& options);

    ShadingStatePtr getRadiance(Scene& scene,
                                RayPtr ray,
                                IntersectionState& istate,
                                float rx,
                                float ry,
                                int instance);
    ColorPtr traceReflection(ShadingState& previous, RayPtr ray, int i);
    ColorPtr traceRefraction(ShadingState& previous, RayPtr ray, int i);
    ColorPtr traceShadow(ShadingState& previous, RayPtr ray);
    ColorPtr getGlobalRadiance(ShadingState& state);
    ColorPtr getIrradiance(ShadingState& state, const image::Color& diffuse);
    ShadingStatePtr traceFinalGather(ShadingState& previous, RayPtr ray, int i);
    void initLightSamples(ShadingState& state);
    void initCausticSamples(ShadingState& state);
    bool calculatePhotons(Scene& scene, PhotonStore& store, int seed);
    void shadePhoton(ShadingState& state, ColorPtr power);
    void traceDiffusePhoton(ShadingState& previous, RayPtr ray, ColorPtr power);
    void traceReflectionPhoton(ShadingState& previous, RayPtr ray, ColorPtr power);
    void traceRefractionPhoton(ShadingState& previous, RayPtr ray, ColorPtr power);

private:
    Scene* currentScene_;
    std::unique_ptr<gi::GIEngine> giEngine_;
    int maxDiffuseDepth_;
    int maxReflectionDepth_;
    int maxRefractionDepth_;
    bool giInitialized_;
    std::mutex giInitMutex_;

    ShadingStatePtr shadeRay(Scene& scene,
                             RayPtr ray,
                             IntersectionState& istate,
                             ShadingState* previous,
                             int bounceIndex,
                             int bounceKind,
                             float rx,
                             float ry,
                             int instance);
    void applyShadowFiltering(Scene& scene, ShadingState& state);
};

}}}  // namespace org::sunflow::core

#endif
