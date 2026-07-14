#ifndef CPP_SUNFLOW_CORE_FORWARD_HPP
#define CPP_SUNFLOW_CORE_FORWARD_HPP

// Opaque forward declarations for core types referenced by IntersectionState
// and ShadingState but not yet ported. Callers may only handle these by
// pointer/reference until the type is fully defined in a later phase.

#include "../sunflow_types.hpp"

#include <memory>

namespace org { namespace sunflow {

namespace math {
class Vector3;
}

namespace image {
class Color;
}

namespace core {

// org.sunflow.core.Instance — geometry instance in the scene. IntersectionState
// holds non-owning Instance* pointers (Java's `current` and `instance` fields).
// Lifetime is managed by the scene, not by IntersectionState.
class Instance;

// Additional opaque types referenced by ShadingState. These are non-owning
// raw pointers in the C++ port — same ownership model as Instance — because
// in Java they are references to scene/server-owned objects whose lifetimes
// outlive any single ShadingState. They will be fully ported in later phases.
class LightServer;
class PhotonStore;
class Ray;
class ShadingState;
class Shader;
class Modifier;
class ParameterList;
class SunflowAPI;

class PhotonStore {
public:
    virtual ~PhotonStore() = default;
    virtual int numEmit() const = 0;
    virtual void store(ShadingState& state,
                       const math::Vector3& direction,
                       const image::Color& power,
                       const image::Color& diffuse) = 0;
    virtual void storeMutablePower(ShadingState& state,
                                   const math::Vector3& direction,
                                   const std::shared_ptr<image::Color>& power,
                                   const image::Color& diffuse) {
        if (power) {
            store(state, direction, *power, diffuse);
        }
    }
    virtual void init() {}
    virtual bool allowDiffuseBounced() const { return true; }
    virtual bool allowReflectionBounced() const { return true; }
    virtual bool allowRefractionBounced() const { return true; }
    virtual bool observesStoredPowerMutation() const { return false; }
};

// org.sunflow.core.RenderObject. The concrete SunflowAPI type is still
// forward-declared while the renderer pipeline is being ported.
class RenderObject {
public:
    virtual ~RenderObject() = default;
    virtual bool update(ParameterList& pl, SunflowAPI* api) = 0;
};

// LightSample is allocated per-shade in significant volume (~10/SS in Java's
// small workload). It now carries the renderer-facing data needed by
// DiffuseShader and area-light sampling while staying cheap to copy.
class LightSample {
public:
    ColorPtr shadowDiffuse;
    ColorPtr shadowSpecular;
    RayPtr shadowRay;
    float directionX;
    float directionY;
    float directionZ;
    float diffuseR;
    float diffuseG;
    float diffuseB;
    float specularR;
    float specularG;
    float specularB;
    float dotNL;
    float distance;
    bool valid;

    LightSample();

    void setDirection(float x, float y, float z, float dist);
    void setShadowRay(RayPtr ray);
    void setRadiance(float dr, float dg, float db, float sr, float sg, float sb);
    void setRadiance(const image::Color& diffuse, const image::Color& specular);
    void traceShadow(ShadingState& state);

    bool isValid() const;

    float dot(const math::Vector3& n) const;
    float dot(float nx, float ny, float nz) const;
};

}}}  // namespace org::sunflow::core

#endif
