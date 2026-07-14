#ifndef CPP_SUNFLOW_RENDER_OBJECT_MAP_HPP
#define CPP_SUNFLOW_RENDER_OBJECT_MAP_HPP

#include "core/forward.hpp"
#include "core/camera.hpp"
#include "core/options.hpp"
#include "image/color.hpp"
#include "math/bounding_box.hpp"
#include "math/matrix4.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace org { namespace sunflow { namespace core {

class Display;
class ImageSampler;
class AccelerationStructure;
class InstanceList;

class Shader : public RenderObject {
public:
    virtual ColorPtr getRadiance(ShadingState& state);
    virtual void scatterPhoton(ShadingState& state, ColorPtr power);
    virtual bool storesPhotons() const;
};
class Modifier : public RenderObject {
public:
    virtual void modify(ShadingState&) {}
};
class PrimitiveList : public RenderObject {
public:
    virtual BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld) = 0;
    virtual int getNumPrimitives() const = 0;
    virtual float getPrimitiveBound(int primID, int i) const = 0;
    virtual void intersectPrimitive(Ray& ray, int primID, IntersectionState& state) = 0;
    virtual void prepareShadingState(ShadingState& state) = 0;
    virtual std::shared_ptr<PrimitiveList> getBakingPrimitives() = 0;
};

class Tesselatable : public RenderObject {
public:
    virtual BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld) = 0;
    virtual std::shared_ptr<PrimitiveList> tesselate() = 0;
};

class Geometry : public RenderObject {
public:
    explicit Geometry(std::shared_ptr<PrimitiveList> primitives);
    explicit Geometry(std::shared_ptr<Tesselatable> tesselatable);

    bool update(ParameterList& pl, SunflowAPI* api) override;
    BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld);
    int getNumPrimitives() const;
    void intersect(Ray& ray, IntersectionState& state);
    void prepareShadingState(ShadingState& state);
    std::shared_ptr<PrimitiveList> getBakingPrimitives();
    std::shared_ptr<PrimitiveList> getPrimitiveList() const;
    std::shared_ptr<AccelerationStructure> getAccelerationStructure() const;

private:
    std::shared_ptr<PrimitiveList> primitives_;
    std::shared_ptr<Tesselatable> tesselatable_;
    std::shared_ptr<AccelerationStructure> accel_;
};

class Instance : public RenderObject {
public:
    Instance();

    bool update(ParameterList& pl, SunflowAPI* api) override;
    void setGeometry(std::shared_ptr<Geometry> geometry);
    void setTransform(const math::Matrix4& objectToWorld);
    bool hasGeometry(const std::shared_ptr<Geometry>& geometry) const;
    void addShader(std::shared_ptr<Shader> shader);
    void addModifier(std::shared_ptr<Modifier> modifier);
    void removeShader(const std::shared_ptr<Shader>& shader);
    void removeModifier(const std::shared_ptr<Modifier>& modifier);
    void updateBounds();
    BoundingBoxPtr getBounds() const;
    int getNumPrimitives() const;
    void intersect(Ray& ray, IntersectionState& state);
    void prepareShadingState(ShadingState& state);
    math::Point3 transformObjectToWorld(const math::Point3& p) const;
    math::Point3 transformWorldToObject(const math::Point3& p) const;
    math::Vector3 transformVectorObjectToWorld(const math::Vector3& v) const;
    math::Vector3 transformVectorWorldToObject(const math::Vector3& v) const;
    math::Vector3 transformNormalObjectToWorld(const math::Vector3& n) const;
    math::Vector3 transformNormalWorldToObject(const math::Vector3& n) const;
    RayPtr transformWorldToObject(const Ray& ray) const;
    Shader* getShader(int i) const;
    Modifier* getModifier(int i) const;
    std::shared_ptr<PrimitiveList> getBakingPrimitives() const;
    std::shared_ptr<Geometry> getGeometry() const;

    std::size_t shaderCount() const;
    std::size_t modifierCount() const;

private:
    std::shared_ptr<Geometry> geometry_;
    std::vector<std::shared_ptr<Shader>> shaders_;
    std::vector<std::shared_ptr<Modifier>> modifiers_;
    math::Matrix4 objectToWorld_;
    math::Matrix4 worldToObject_;
    bool hasTransform_;
    BoundingBoxPtr bounds_;
};

class LightSource : public RenderObject {
public:
    virtual int getNumSamples() const;
    virtual void getSamples(ShadingState& state);
    virtual image::Color getPower() const;
    virtual void getPhoton(double randX1,
                           double randY1,
                           double randX2,
                           double randY2,
                           math::Point3& point,
                           math::Vector3& direction,
                           image::Color& power) const;
};

class Scene {
public:
    Scene();

    int getThreads() const;
    int getThreadPriority() const;
    void setCamera(std::shared_ptr<Camera> camera);
    std::shared_ptr<Camera> getCamera() const;
    void setAccelerationMode(std::string mode);
    const std::string& accelerationMode() const;

    void setInstanceLists(std::vector<std::shared_ptr<Instance>> instances,
                          std::vector<std::shared_ptr<Instance>> infinite);
    void setLightList(std::vector<std::shared_ptr<LightSource>> lights);
    const std::vector<std::shared_ptr<LightSource>>& getLightList() const;
    const std::vector<std::shared_ptr<Instance>>& getFiniteInstances() const;
    const std::vector<std::shared_ptr<Instance>>& getInfiniteInstances() const;
    void intersect(Ray& ray, IntersectionState& state);

    ShadingStatePtr getRadiance(IntersectionState& istate,
                                float rx,
                                float ry,
                                double lensU,
                                double lensV,
                                double time,
                                int instance);
    void render(Options& options, ImageSampler* sampler, Display* display);

    std::size_t finiteInstanceCount() const;
    std::size_t infiniteInstanceCount() const;
    std::size_t lightCount() const;
    int imageWidth() const;
    int imageHeight() const;
    bool accelerationNeedsRebuild() const;
    std::shared_ptr<AccelerationStructure> getAccelerationStructure() const;

private:
    std::vector<std::shared_ptr<Instance>> instances_;
    std::vector<std::shared_ptr<Instance>> infinite_;
    std::vector<std::shared_ptr<LightSource>> lights_;
    std::shared_ptr<InstanceList> instanceList_;
    std::shared_ptr<AccelerationStructure> accel_;
    std::shared_ptr<LightServer> lightServer_;
    std::shared_ptr<Camera> camera_;
    std::string accelMode_;
    int imageWidth_;
    int imageHeight_;
    int threads_;
    bool lowPriority_;
    bool rebuildAccel_;

    void buildAcceleration();
};

}}}  // namespace org::sunflow::core

namespace org { namespace sunflow {

class RenderObjectMap {
public:
    enum class RenderObjectType {
        Unknown,
        Shader,
        Modifier,
        Geometry,
        Instance,
        Light,
        Camera,
        Options
    };

    RenderObjectMap();

    bool has(const std::string& name) const;
    void remove(const std::string& name);
    bool update(const std::string& name, core::ParameterList& pl, core::SunflowAPI* api);
    void updateScene(core::Scene& scene);

    void put(const std::string& name, std::shared_ptr<core::Shader> shader);
    void put(const std::string& name, std::shared_ptr<core::Modifier> modifier);
    void put(const std::string& name, std::shared_ptr<core::PrimitiveList> primitives);
    void put(const std::string& name, std::shared_ptr<core::Tesselatable> tesselatable);
    void put(const std::string& name, std::shared_ptr<core::Instance> instance);
    void put(const std::string& name, std::shared_ptr<core::LightSource> light);
    void put(const std::string& name, std::shared_ptr<core::Camera> camera);
    void put(const std::string& name, std::shared_ptr<core::Options> options);

    std::shared_ptr<core::Geometry> lookupGeometry(const std::string& name) const;
    std::shared_ptr<core::Instance> lookupInstance(const std::string& name) const;
    std::shared_ptr<core::Camera> lookupCamera(const std::string& name) const;
    std::shared_ptr<core::Options> lookupOptions(const std::string& name) const;
    std::shared_ptr<core::Shader> lookupShader(const std::string& name) const;
    std::shared_ptr<core::Modifier> lookupModifier(const std::string& name) const;
    std::shared_ptr<core::LightSource> lookupLight(const std::string& name) const;

    bool needsInstanceListRebuild() const;
    bool needsLightListRebuild() const;

private:
    struct RenderObjectHandle {
        std::shared_ptr<core::RenderObject> object;
        RenderObjectType type;

        RenderObjectHandle();
        RenderObjectHandle(std::shared_ptr<core::RenderObject> object_, RenderObjectType type_);

        bool update(core::ParameterList& pl, core::SunflowAPI* api);
        const char* typeName() const;
    };

    std::unordered_map<std::string, RenderObjectHandle> renderObjects_;
    bool rebuildInstanceList_;
    bool rebuildLightList_;

    template <typename T>
    std::shared_ptr<T> lookupAs(const std::string& name, RenderObjectType type) const;
};

}}  // namespace org::sunflow

#endif
