#include "render_object_map.hpp"
#include "core/camera/pinhole_lens.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "math/matrix4.hpp"

#include <iostream>
#include <cmath>

using org::sunflow::RenderObjectMap;
using org::sunflow::core::LightSource;
using org::sunflow::core::Modifier;
using org::sunflow::core::Options;
using org::sunflow::core::ParameterList;
using org::sunflow::core::PrimitiveList;
using org::sunflow::core::Scene;
using org::sunflow::core::Shader;

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

class TestShader final : public Shader {
public:
    bool update(ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }
};

class TestModifier final : public Modifier {
public:
    bool update(ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }
};

class TestLight final : public LightSource {
public:
    bool update(ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        return true;
    }
};

class TestPrimitiveList final : public PrimitiveList {
public:
    explicit TestPrimitiveList(bool success_) : success(success_), updates(0) {}

    bool update(ParameterList& pl, org::sunflow::core::SunflowAPI* api) override {
        (void) pl;
        (void) api;
        ++updates;
        return success;
    }

    org::sunflow::BoundingBoxPtr getWorldBounds(const org::sunflow::math::Matrix4* objectToWorld) override {
        (void) objectToWorld;
        return std::make_shared<org::sunflow::math::BoundingBox>(1.0f);
    }

    int getNumPrimitives() const override {
        return 1;
    }

    float getPrimitiveBound(int primID, int i) const override {
        (void) primID;
        return i % 2 == 0 ? -1.0f : 1.0f;
    }

    void intersectPrimitive(org::sunflow::core::Ray& ray, int primID,
                            org::sunflow::core::IntersectionState& state) override {
        (void) ray;
        state.setIntersection(primID, 0.0f, 0.0f);
    }

    void prepareShadingState(org::sunflow::core::ShadingState& state) override {
        (void) state;
    }

    std::shared_ptr<PrimitiveList> getBakingPrimitives() override {
        return {};
    }

    bool success;
    int updates;
};

}  // namespace

int main() {
    RenderObjectMap map;
    ParameterList params;
    Scene scene;

    auto shader = std::make_shared<TestShader>();
    auto modifier = std::make_shared<TestModifier>();
    auto primitives = std::make_shared<TestPrimitiveList>(true);
    auto instance = std::make_shared<org::sunflow::core::Instance>();
    auto light = std::make_shared<TestLight>();
    auto camera = std::make_shared<org::sunflow::core::Camera>(
        std::make_shared<org::sunflow::core::camera::PinholeLens>());
    auto options = std::make_shared<Options>();

    map.put("shader", shader);
    map.put("modifier", modifier);
    map.put("geometry", std::static_pointer_cast<PrimitiveList>(primitives));
    map.put("instance", instance);
    map.put("light", light);
    map.put("camera", camera);
    map.put("options", options);

    require(map.has("shader"), "has shader");
    require(map.lookupShader("shader") == shader, "lookup shader");
    require(map.lookupModifier("modifier") == modifier, "lookup modifier");
    require(map.lookupGeometry("geometry") != nullptr, "lookup geometry");
    require(map.lookupInstance("instance") == instance, "lookup instance");
    require(map.lookupLight("light") == light, "lookup light");
    require(map.lookupCamera("camera") == camera, "lookup camera");
    require(map.lookupOptions("options") == options, "lookup options");
    require(map.lookupShader("geometry") == nullptr, "wrong typed lookup");

    auto geometry = map.lookupGeometry("geometry");
    instance->setGeometry(geometry);
    instance->addShader(shader);
    instance->addModifier(modifier);

    require(map.update("geometry", params, nullptr), "update geometry");
    require(primitives->updates == 1, "geometry delegates update");
    require(map.needsInstanceListRebuild(), "geometry marks instance rebuild");
    require(map.update("instance", params, nullptr), "update instance");
    map.updateScene(scene);
    require(!map.needsInstanceListRebuild(), "instance rebuild cleared");
    require(scene.finiteInstanceCount() == 1, "scene instance list");

    require(map.update("light", params, nullptr), "update light");
    require(map.needsLightListRebuild(), "light marks light rebuild");
    map.updateScene(scene);
    require(!map.needsLightListRebuild(), "light rebuild cleared");
    require(scene.lightCount() == 1, "scene light list");

    ParameterList optionUpdate;
    optionUpdate.addInteger("resolutionX", 32);
    require(map.update("options", optionUpdate, nullptr), "update options");
    require(options->getInt("resolutionX", 0) == 32, "options merge through map");

    require(instance->shaderCount() == 1, "shader attached");
    require(instance->modifierCount() == 1, "modifier attached");
    require(instance->getShader(0) == shader.get(), "shader lookup slot 0");
    require(instance->getShader(99) == nullptr, "shader lookup out of range is null");
    require(instance->getModifier(0) == modifier.get(), "modifier lookup slot 0");
    require(instance->getModifier(99) == nullptr, "modifier lookup out of range is null");

    instance->setTransform(*org::sunflow::math::Matrix4::translation(3.0f, 4.0f, 5.0f));
    org::sunflow::math::Point3 localPoint(1.0f, 2.0f, 3.0f);
    org::sunflow::math::Point3 worldPoint = instance->transformObjectToWorld(localPoint);
    require(close(worldPoint.x, 4.0f) && close(worldPoint.y, 6.0f) && close(worldPoint.z, 8.0f),
            "object point transforms to world");
    org::sunflow::math::Point3 roundTrip = instance->transformWorldToObject(worldPoint);
    require(close(roundTrip.x, localPoint.x) && close(roundTrip.y, localPoint.y) &&
            close(roundTrip.z, localPoint.z), "world point transforms to object");
    org::sunflow::math::Vector3 localVector(1.0f, 0.0f, 0.0f);
    org::sunflow::math::Vector3 worldVector = instance->transformVectorObjectToWorld(localVector);
    require(close(worldVector.x, 1.0f) && close(worldVector.y, 0.0f) &&
            close(worldVector.z, 0.0f), "vector transform ignores translation");

    map.remove("shader");
    map.remove("modifier");
    require(instance->shaderCount() == 0, "shader removal detached");
    require(instance->modifierCount() == 0, "modifier removal detached");

    map.remove("geometry");
    require(!map.has("geometry"), "geometry removed");
    require(!map.has("instance"), "dependent instance removed");
    require(map.needsInstanceListRebuild(), "dependent instance removal marks rebuild");

    auto badPrims = std::make_shared<TestPrimitiveList>(false);
    map.put("badGeometry", std::static_pointer_cast<PrimitiveList>(badPrims));
    require(!map.update("badGeometry", params, nullptr), "failed update returns false");
    require(!map.has("badGeometry"), "failed update removes object");

    return 0;
}
