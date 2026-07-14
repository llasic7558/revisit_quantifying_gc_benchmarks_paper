#include "benchmark_scene.hpp"

#include "core/camera.hpp"
#include "core/camera/pinhole_lens.hpp"
#include "core/primitive/sphere.hpp"
#include "core/primitive/triangle_mesh.hpp"
#include "core/primitive/triangle_mesh_light.hpp"
#include "core/shader/diffuse_shader.hpp"
#include "core/shader/glass_shader.hpp"
#include "core/shader/mirror_shader.hpp"
#include "core/tesselatable/teapot.hpp"

#include <cmath>
#include <memory>
#include <unordered_map>

namespace org { namespace sunflow { namespace benchmark {

namespace {

using core::ParameterList;

constexpr float kMinX = -200.0f;
constexpr float kMaxX =  200.0f;
constexpr float kMinY = -160.0f;
constexpr float kMaxY =  240.0f;
constexpr float kMinZ = -250.0f;
constexpr float kMaxZ =  200.0f;
constexpr float kPi = 3.14159265358979323846f;

std::vector<float> cornellWallPoints() {
    return {
        kMinX, kMinY, kMinZ,
        kMaxX, kMinY, kMinZ,
        kMaxX, kMinY, kMaxZ,
        kMinX, kMinY, kMaxZ,
        kMinX, kMaxY, kMinZ,
        kMaxX, kMaxY, kMinZ,
        kMaxX, kMaxY, kMaxZ,
        kMinX, kMaxY, kMaxZ,
    };
}

std::vector<int> cornellWallTriangles() {
    return {
        0, 1, 2, 2, 3, 0,
        4, 5, 6, 6, 7, 4,
        1, 2, 5, 5, 6, 2,
        2, 3, 6, 6, 7, 3,
        0, 3, 4, 4, 7, 3,
    };
}

std::vector<float> lightPoints() {
    return {
        -50.0f, kMaxY - 1.0f, -50.0f,
         50.0f, kMaxY - 1.0f, -50.0f,
         50.0f, kMaxY - 1.0f,  50.0f,
        -50.0f, kMaxY - 1.0f,  50.0f,
    };
}

std::vector<int> lightTriangles() {
    return {0, 1, 2, 2, 3, 0};
}

math::Matrix4 copyOf(const std::shared_ptr<math::Matrix4>& matrix) {
    return *matrix;
}

math::Matrix4 sphereTransform(float x, float y, float z, float radius) {
    return copyOf(math::Matrix4::translation(x, y, z)->multiply(*math::Matrix4::scale(radius)));
}

math::Matrix4 teapotTransformOne() {
    auto xform = math::Matrix4::translation(80.0f, -50.0f, 100.0f)
        ->multiply(*math::Matrix4::rotateX(-kPi / 6.0f))
        ->multiply(*math::Matrix4::rotateY(kPi / 4.0f))
        ->multiply(*math::Matrix4::rotateX(-kPi / 2.0f)
                       ->multiply(*math::Matrix4::scale(1.2f)));
    return *xform;
}

math::Matrix4 teapotTransformTwo() {
    auto xform = math::Matrix4::translation(-80.0f, -160.0f, 50.0f)
        ->multiply(*math::Matrix4::rotateY(kPi / 4.0f))
        ->multiply(*math::Matrix4::rotateX(-kPi / 2.0f)
                       ->multiply(*math::Matrix4::scale(1.2f)));
    return *xform;
}

void updateOptions(core::Options& options, ParameterList& params) {
    options.update(params, nullptr);
    params.clear(false);
}

void updateDiffuseShader(const std::shared_ptr<core::shader::DiffuseShader>& shader,
                         const image::Color& diffuse) {
    ParameterList params;
    params.addColor("diffuse", diffuse);
    shader->update(params, nullptr);
}

void updateMirrorShader(const std::shared_ptr<core::shader::MirrorShader>& shader,
                        const image::Color& color) {
    ParameterList params;
    params.addColor("color", color);
    shader->update(params, nullptr);
}

void updateGlassShader(const std::shared_ptr<core::shader::GlassShader>& shader,
                       float eta) {
    ParameterList params;
    params.addFloat("eta", eta);
    shader->update(params, nullptr);
}

std::shared_ptr<core::Geometry> buildTriangleMeshGeometry(const GeometrySpec& spec,
                                                          const std::string& accelName) {
    auto mesh = std::make_shared<core::primitive::TriangleMesh>();
    ParameterList params;
    params.addPoints("points", ParameterList::InterpolationType::Vertex, spec.points);
    params.addIntegerArray("triangles", spec.triangles);
    params.addString("accel", accelName);
    if (!spec.faceShaders.empty()) {
        params.addIntegerArray("faceshaders", spec.faceShaders);
    }

    auto geometry = std::make_shared<core::Geometry>(mesh);
    if (!geometry->update(params, nullptr)) {
        return {};
    }
    return geometry;
}

struct TriangleMeshLightBundle {
    std::shared_ptr<core::primitive::TriangleMeshLight> light;
    std::shared_ptr<core::Geometry> geometry;
};

TriangleMeshLightBundle buildTriangleMeshLight(const GeometrySpec& spec,
                                               const std::string& accelName) {
    auto light = std::make_shared<core::primitive::TriangleMeshLight>();
    ParameterList params;
    params.addPoints("points", ParameterList::InterpolationType::Vertex, spec.points);
    params.addIntegerArray("triangles", spec.triangles);
    params.addString("accel", accelName);
    params.addColor("radiance", spec.radiance);
    params.addInteger("samples", spec.samples);
    if (!light->update(params, nullptr)) {
        return {};
    }
    auto geometry = std::make_shared<core::Geometry>(light);
    if (!geometry->update(params, nullptr)) {
        return {};
    }
    return {light, geometry};
}

std::shared_ptr<core::Geometry> buildSphereGeometry(const std::string& accelName) {
    auto sphere = std::make_shared<core::primitive::Sphere>();
    ParameterList params;
    params.addString("accel", accelName);
    auto geometry = std::make_shared<core::Geometry>(sphere);
    if (!geometry->update(params, nullptr)) {
        return {};
    }
    return geometry;
}

std::shared_ptr<core::Geometry> buildTeapotGeometry(const std::string& accelName) {
    auto teapot = std::make_shared<core::tesselatable::Teapot>();
    ParameterList params;
    params.addString("accel", accelName);
    auto geometry = std::make_shared<core::Geometry>(teapot);
    if (!geometry->update(params, nullptr)) {
        return {};
    }
    return geometry;
}

std::shared_ptr<core::Instance> buildInstance(
    const InstanceSpec& spec,
    const std::shared_ptr<core::Geometry>& geometry,
    const std::unordered_map<std::string, std::shared_ptr<core::Shader>>& shaders) {
    if (!geometry) {
        return {};
    }
    auto instance = std::make_shared<core::Instance>();
    instance->setGeometry(geometry);
    if (spec.hasTransform) {
        instance->setTransform(spec.transform);
    }
    for (const auto& shaderName : spec.shaders) {
        auto shader = shaders.find(shaderName);
        if (shader != shaders.end()) {
            instance->addShader(shader->second);
        }
    }
    instance->updateBounds();
    return instance;
}

std::shared_ptr<core::Camera> buildCamera(const CameraSpec& spec) {
    auto camera = std::make_shared<core::Camera>(
        std::make_shared<core::camera::PinholeLens>());
    ParameterList params;
    params.addPoints("eye", ParameterList::InterpolationType::None,
                     {spec.eye.x, spec.eye.y, spec.eye.z});
    params.addPoints("target", ParameterList::InterpolationType::None,
                     {spec.target.x, spec.target.y, spec.target.z});
    params.addVectors("up", ParameterList::InterpolationType::None,
                      {spec.up.x, spec.up.y, spec.up.z});
    params.addFloat("fov", spec.fov);
    params.addFloat("aspect", 1.0f);
    if (!camera->update(params, nullptr)) {
        return {};
    }
    return camera;
}

}  // namespace

BenchmarkSceneDescription buildBenchmarkScene(int resolution, int threads) {
    BenchmarkSceneDescription scene{};
    scene.resolution = resolution;
    scene.threads = threads;

    ParameterList params;
    params.addInteger("threads", threads);
    params.addBoolean("threads.lowPriority", false);
    params.addInteger("resolutionX", resolution);
    params.addInteger("resolutionY", resolution);
    params.addInteger("aa.min", -1);
    params.addInteger("aa.max", 1);
    params.addString("filter", "triangle");
    params.addInteger("depths.diffuse", 2);
    params.addInteger("depths.reflection", 2);
    params.addInteger("depths.refraction", 2);
    params.addString("bucket.order", "hilbert");
    params.addInteger("bucket.size", 32);
    params.addString("gi.engine", "igi");
    params.addInteger("gi.igi.samples", 90);
    params.addFloat("gi.igi.c", 0.000008f);
    updateOptions(scene.options, params);

    scene.camera = CameraSpec{
        "main_camera",
        "PinholeLens",
        math::Point3(0.0f, 0.0f, -600.0f),
        math::Point3(0.0f, 0.0f, 0.0f),
        math::Vector3(0.0f, 1.0f, 0.0f),
        45.0f,
    };
    params.addPoints("eye", ParameterList::InterpolationType::None, {0.0f, 0.0f, -600.0f});
    params.addPoints("target", ParameterList::InterpolationType::None, {0.0f, 0.0f, 0.0f});
    params.addVectors("up", ParameterList::InterpolationType::None, {0.0f, 1.0f, 0.0f});
    params.addFloat("fov", 45.0f);
    params.addString("camera", "main_camera");
    updateOptions(scene.options, params);

    const image::Color gray(0.70f, 0.70f, 0.70f);
    const image::Color blue(0.25f, 0.25f, 0.80f);
    const image::Color red(0.80f, 0.25f, 0.25f);
    const image::Color emit(15.0f, 15.0f, 15.0f);

    scene.shaders.push_back({"gray_shader", "DiffuseShader", image::Color(), gray, 0.0f});
    scene.shaders.push_back({"red_shader", "DiffuseShader", image::Color(), red, 0.0f});
    scene.shaders.push_back({"blue_shader", "DiffuseShader", image::Color(), blue, 0.0f});

    scene.geometries.push_back({
        "walls", "TriangleMesh", cornellWallPoints(), cornellWallTriangles(),
        {0, 0, 0, 0, 1, 1, 0, 0, 2, 2}, image::Color(), 0,
    });
    scene.instances.push_back({
        "walls.instance", "walls",
        {"gray_shader", "red_shader", "blue_shader"},
        false, math::Matrix4(),
    });

    scene.geometries.push_back({
        "light", "TriangleMeshLight", lightPoints(), lightTriangles(), {},
        emit, 8,
    });
    scene.shaders.push_back({"light.shader", "TriangleMeshLight", image::Color(), image::Color(), 0.0f});
    scene.instances.push_back({
        "light.instance", "light", {"light.shader"}, false, math::Matrix4(),
    });
    scene.lights.push_back({"light.light[0]", "TriangleMeshLight.TriangleLight", "light", 0});
    scene.lights.push_back({"light.light[1]", "TriangleMeshLight.TriangleLight", "light", 1});

    scene.shaders.push_back({"Glass", "GlassShader", image::Color(), image::Color(), 1.6f});
    scene.geometries.push_back({"glass_sphere", "Sphere", {}, {}, {}, image::Color(), 0});
    scene.instances.push_back({
        "glass_sphere.instance", "glass_sphere", {"Glass"}, true,
        sphereTransform(-120.0f, kMinY + 55.0f, -150.0f, 50.0f),
    });

    scene.shaders.push_back({"Mirror", "MirrorShader", gray, image::Color(), 0.0f});
    scene.geometries.push_back({"mirror_sphere", "Sphere", {}, {}, {}, image::Color(), 0});
    scene.instances.push_back({
        "mirror_sphere.instance", "mirror_sphere", {"Mirror"}, true,
        sphereTransform(100.0f, kMinY + 60.0f, -50.0f, 50.0f),
    });

    scene.geometries.push_back({"teapot", "Teapot", {}, {}, {}, image::Color(), 0});
    scene.instances.push_back({
        "teapot.instance1", "teapot", {"gray_shader"}, true, teapotTransformOne(),
    });
    scene.instances.push_back({
        "teapot.instance2", "teapot", {"gray_shader"}, true, teapotTransformTwo(),
    });

    return scene;
}

BenchmarkRenderScene buildBenchmarkRenderScene(int resolution, int threads) {
    return buildBenchmarkRenderScene(resolution, threads, BenchmarkAccelerationConfig{});
}

BenchmarkRenderScene buildBenchmarkRenderScene(int resolution,
                                               int threads,
                                               const BenchmarkAccelerationConfig& accelConfig) {
    BenchmarkRenderScene renderScene;
    renderScene.description = buildBenchmarkScene(resolution, threads);
    renderScene.scene.setCamera(buildCamera(renderScene.description.camera));
    renderScene.scene.setAccelerationMode(accelConfig.sceneAccel);

    std::unordered_map<std::string, std::shared_ptr<core::Shader>> shaders;
    for (const auto& shaderSpec : renderScene.description.shaders) {
        if (shaderSpec.type == "DiffuseShader") {
            auto shader = std::make_shared<core::shader::DiffuseShader>();
            updateDiffuseShader(shader, shaderSpec.diffuse);
            shaders.emplace(shaderSpec.name, shader);
        } else if (shaderSpec.type == "MirrorShader") {
            auto shader = std::make_shared<core::shader::MirrorShader>();
            updateMirrorShader(shader, shaderSpec.color);
            shaders.emplace(shaderSpec.name, shader);
        } else if (shaderSpec.type == "GlassShader") {
            auto shader = std::make_shared<core::shader::GlassShader>();
            updateGlassShader(shader, shaderSpec.eta);
            shaders.emplace(shaderSpec.name, shader);
        }
    }

    std::unordered_map<std::string, std::shared_ptr<core::Geometry>> geometries;
    std::vector<std::shared_ptr<core::LightSource>> lights;
    for (const auto& geometrySpec : renderScene.description.geometries) {
        if (geometrySpec.type == "TriangleMesh") {
            geometries.emplace(geometrySpec.name,
                               buildTriangleMeshGeometry(geometrySpec, accelConfig.geometryAccel));
        } else if (geometrySpec.type == "TriangleMeshLight") {
            auto lightBundle = buildTriangleMeshLight(geometrySpec, accelConfig.geometryAccel);
            if (lightBundle.light && lightBundle.geometry) {
                geometries.emplace(geometrySpec.name, lightBundle.geometry);
                shaders.emplace("light.shader", std::static_pointer_cast<core::Shader>(lightBundle.light));
                for (int primID = 0; primID < lightBundle.light->getNumPrimitives(); ++primID) {
                    lights.push_back(
                        std::make_shared<core::primitive::TriangleMeshLightSource>(lightBundle.light, primID));
                }
            }
        } else if (geometrySpec.type == "Sphere") {
            geometries.emplace(geometrySpec.name, buildSphereGeometry(accelConfig.geometryAccel));
        } else if (geometrySpec.type == "Teapot") {
            geometries.emplace(geometrySpec.name, buildTeapotGeometry(accelConfig.geometryAccel));
        }
    }

    std::vector<std::shared_ptr<core::Instance>> instances;
    for (const auto& instanceSpec : renderScene.description.instances) {
        auto geometry = geometries.find(instanceSpec.geometryName);
        if (geometry == geometries.end()) {
            continue;
        }
        auto instance = buildInstance(instanceSpec, geometry->second, shaders);
        if (instance) {
            instances.push_back(instance);
        }
    }

    renderScene.scene.setInstanceLists(std::move(instances), {});
    renderScene.scene.setLightList(std::move(lights));
    renderScene.complete = true;
    renderScene.status =
        "benchmark scene render path complete; validation controls promotion";
    return renderScene;
}

}}}  // namespace org::sunflow::benchmark
