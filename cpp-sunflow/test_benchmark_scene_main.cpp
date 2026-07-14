#include "benchmark_scene.hpp"
#include "core/accel/bounding_interval_hierarchy.hpp"
#include "core/accel/kd_tree.hpp"
#include "core/accel/null_accelerator.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using org::sunflow::benchmark::buildBenchmarkRenderScene;
using org::sunflow::benchmark::buildBenchmarkScene;

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b) {
    return std::fabs(a - b) < 1.0e-5f;
}

struct HitRecord {
    bool hit = false;
    std::string instanceName;
    int primitiveID = -1;
    float u = 0.0f;
    float v = 0.0f;
    float t = 0.0f;
};

std::shared_ptr<org::sunflow::core::Instance> findInstance(
    const org::sunflow::benchmark::BenchmarkRenderScene& renderScene,
    const std::string& name) {
    const auto& instances = renderScene.scene.getFiniteInstances();
    for (std::size_t i = 0; i < instances.size() && i < renderScene.description.instances.size(); ++i) {
        if (renderScene.description.instances[i].name == name) {
            return instances[i];
        }
    }
    return {};
}

std::string instanceNameFor(const org::sunflow::benchmark::BenchmarkRenderScene& renderScene,
                            const org::sunflow::core::Instance* instance) {
    if (!instance) {
        return {};
    }
    const auto& instances = renderScene.scene.getFiniteInstances();
    for (std::size_t i = 0; i < instances.size() && i < renderScene.description.instances.size(); ++i) {
        if (instances[i].get() == instance) {
            return renderScene.description.instances[i].name;
        }
    }
    return {};
}

HitRecord trace(org::sunflow::benchmark::BenchmarkRenderScene& renderScene,
                const org::sunflow::core::Ray& probe) {
    org::sunflow::core::Ray ray(probe);
    org::sunflow::core::IntersectionState state;
    renderScene.scene.intersect(ray, state);

    HitRecord hit;
    hit.hit = state.hit();
    hit.instanceName = instanceNameFor(renderScene, state.instance);
    hit.primitiveID = state.id;
    hit.u = state.u;
    hit.v = state.v;
    hit.t = ray.getMax();
    return hit;
}

org::sunflow::core::Ray representativeRay(
    org::sunflow::benchmark::BenchmarkRenderScene& renderScene,
    const std::string& instanceName) {
    auto instance = findInstance(renderScene, instanceName);
    require(instance != nullptr, "benchmark instance exists");
    auto bounds = instance->getBounds();
    require(bounds != nullptr && !bounds->isEmpty(), "benchmark instance bounds");
    auto center = bounds->getCenter();
    auto extents = bounds->getExtents();
    require(center != nullptr && extents != nullptr, "benchmark instance center/extents");

    if (instanceName == "light.instance") {
        return org::sunflow::core::Ray(org::sunflow::math::Point3(center->x, center->y - 200.0f, center->z),
                                       org::sunflow::math::Point3(center->x, center->y, center->z));
    }

    const std::vector<float> offsets = {0.0f, -0.45f, 0.45f, -0.2f, 0.2f};
    const float padX = std::max(200.0f, extents->x * 4.0f + 10.0f);
    const float padY = std::max(200.0f, extents->y * 4.0f + 10.0f);
    const float padZ = std::max(200.0f, extents->z * 4.0f + 10.0f);
    const std::vector<org::sunflow::math::Point3> origins = {
        org::sunflow::math::Point3(center->x, center->y, center->z - padZ),
        org::sunflow::math::Point3(center->x, center->y, center->z + padZ),
        org::sunflow::math::Point3(center->x, center->y + padY, center->z),
        org::sunflow::math::Point3(center->x - padX, center->y, center->z),
        org::sunflow::math::Point3(center->x + padX, center->y, center->z),
    };

    for (const auto& origin : origins) {
        for (float ox : offsets) {
            for (float oy : offsets) {
                for (float oz : offsets) {
                    org::sunflow::math::Point3 target(center->x + extents->x * ox,
                                                      center->y + extents->y * oy,
                                                      center->z + extents->z * oz);
                    org::sunflow::core::Ray ray(origin, target);
                    auto hit = trace(renderScene, ray);
                    if (hit.hit && hit.instanceName == instanceName) {
                        return ray;
                    }
                }
            }
        }
    }

    require(false, "representative ray found");
    return org::sunflow::core::Ray();
}

void requireSameHit(const HitRecord& a, const HitRecord& b, const char* message) {
    require(a.hit == b.hit, message);
    require(a.instanceName == b.instanceName, message);
    require(a.primitiveID == b.primitiveID, message);
    require(close(a.u, b.u), message);
    require(close(a.v, b.v), message);
    require(close(a.t, b.t), message);
}

}  // namespace

int main() {
    auto scene = buildBenchmarkScene(1024, 4);

    require(scene.resolution == 1024, "resolution");
    require(scene.threads == 4, "threads");
    require(scene.options.getInt("resolutionX", 0) == 1024, "option resolutionX");
    require(scene.options.getInt("resolutionY", 0) == 1024, "option resolutionY");
    require(scene.options.getString("bucket.order", "") == "hilbert", "bucket order");
    require(scene.options.getString("gi.engine", "") == "igi", "gi engine");
    require(scene.options.getString("camera", "") == "main_camera", "camera option");

    require(scene.camera.name == "main_camera", "camera name");
    require(scene.camera.lensType == "PinholeLens", "camera lens");
    require(close(scene.camera.eye.z, -600.0f), "camera eye");

    require(scene.shaders.size() == 6, "shader count");
    require(scene.geometries.size() == 5, "geometry count");
    require(scene.instances.size() == 6, "instance count");
    require(scene.lights.size() == 2, "light count");

    require(scene.geometries[0].name == "walls", "walls geometry");
    require(scene.geometries[0].points.size() == 24, "walls points");
    require(scene.geometries[0].triangles.size() == 30, "walls triangles");
    require(scene.geometries[0].faceShaders.size() == 10, "walls face shaders");
    require(scene.instances[0].shaders.size() == 3, "walls shader binding");

    require(scene.geometries[1].name == "light", "light geometry");
    require(scene.geometries[1].points.size() == 12, "light points");
    require(scene.geometries[1].triangles.size() == 6, "light triangles");
    require(scene.geometries[1].samples == 8, "light samples");
    require(close(scene.geometries[1].radiance.getR(), 15.0f), "light radiance");

    require(scene.instances[2].name == "glass_sphere.instance", "glass instance");
    require(scene.instances[2].hasTransform, "glass transform flag");
    require(close(scene.instances[2].transform.at(0, 0), 50.0f), "glass transform scale");
    require(close(scene.instances[2].transform.at(0, 3), -120.0f), "glass transform x");
    require(close(scene.shaders[4].eta, 1.6f), "glass eta");

    require(scene.instances[4].name == "teapot.instance1", "teapot instance1");
    require(scene.instances[5].name == "teapot.instance2", "teapot instance2");
    require(scene.lights[0].name == "light.light[0]" &&
            scene.lights[1].name == "light.light[1]", "triangle light names");

    auto renderScene = buildBenchmarkRenderScene(32, 1);
    require(renderScene.scene.lightCount() == 2, "runtime triangle light source count");

    org::sunflow::benchmark::BenchmarkAccelerationConfig nullConfig;
    nullConfig.sceneAccel = "null";
    nullConfig.geometryAccel = "null";
    auto nullRenderScene = buildBenchmarkRenderScene(32, 1, nullConfig);

    org::sunflow::benchmark::BenchmarkAccelerationConfig autoConfig;
    auto autoRenderScene = buildBenchmarkRenderScene(32, 1, autoConfig);

    const std::vector<std::string> names = {
        "walls.instance",
        "light.instance",
        "glass_sphere.instance",
        "mirror_sphere.instance",
        "teapot.instance1",
        "teapot.instance2",
    };

    std::vector<org::sunflow::core::Ray> rays;
    rays.reserve(names.size());
    for (const auto& name : names) {
        rays.push_back(representativeRay(nullRenderScene, name));
    }

    require(autoRenderScene.scene.accelerationNeedsRebuild(), "scene rebuild pending before first trace");
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto nullHit = trace(nullRenderScene, rays[i]);
        auto autoHit = trace(autoRenderScene, rays[i]);
        requireSameHit(nullHit, autoHit, names[i].c_str());
    }

    require(dynamic_cast<org::sunflow::core::accel::NullAccelerator*>(
                nullRenderScene.scene.getAccelerationStructure().get()) != nullptr,
            "null benchmark scene uses null accelerator");
    require(dynamic_cast<org::sunflow::core::accel::BoundingIntervalHierarchy*>(
                autoRenderScene.scene.getAccelerationStructure().get()) != nullptr,
            "auto benchmark scene uses BIH");

    auto walls = findInstance(autoRenderScene, "walls.instance");
    auto light = findInstance(autoRenderScene, "light.instance");
    auto glass = findInstance(autoRenderScene, "glass_sphere.instance");
    auto mirror = findInstance(autoRenderScene, "mirror_sphere.instance");
    auto teapot1 = findInstance(autoRenderScene, "teapot.instance1");
    auto teapot2 = findInstance(autoRenderScene, "teapot.instance2");
    require(walls && light && glass && mirror && teapot1 && teapot2, "runtime benchmark instances exist");

    require(dynamic_cast<org::sunflow::core::accel::KDTree*>(
                walls->getGeometry()->getAccelerationStructure().get()) != nullptr,
            "walls use kdtree");
    require(dynamic_cast<org::sunflow::core::accel::NullAccelerator*>(
                light->getGeometry()->getAccelerationStructure().get()) != nullptr,
            "light mesh uses null accelerator for two triangles");
    require(dynamic_cast<org::sunflow::core::accel::NullAccelerator*>(
                glass->getGeometry()->getAccelerationStructure().get()) != nullptr,
            "glass sphere uses null accelerator");
    require(dynamic_cast<org::sunflow::core::accel::NullAccelerator*>(
                mirror->getGeometry()->getAccelerationStructure().get()) != nullptr,
            "mirror sphere uses null accelerator");
    require(dynamic_cast<org::sunflow::core::accel::KDTree*>(
                teapot1->getGeometry()->getAccelerationStructure().get()) != nullptr,
            "teapot one uses kdtree");
    require(dynamic_cast<org::sunflow::core::accel::KDTree*>(
                teapot2->getGeometry()->getAccelerationStructure().get()) != nullptr,
            "teapot two uses kdtree");

    return 0;
}
