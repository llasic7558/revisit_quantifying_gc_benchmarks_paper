#ifndef CPP_SUNFLOW_BENCHMARK_SCENE_HPP
#define CPP_SUNFLOW_BENCHMARK_SCENE_HPP

#include "core/options.hpp"
#include "render_object_map.hpp"
#include "image/color.hpp"
#include "math/matrix4.hpp"
#include "math/point3.hpp"
#include "math/vector3.hpp"

#include <string>
#include <vector>

namespace org { namespace sunflow { namespace benchmark {

struct CameraSpec {
    std::string name;
    std::string lensType;
    math::Point3 eye;
    math::Point3 target;
    math::Vector3 up;
    float fov;
};

struct ShaderSpec {
    std::string name;
    std::string type;
    image::Color color;
    image::Color diffuse;
    float eta;
};

struct GeometrySpec {
    std::string name;
    std::string type;
    std::vector<float> points;
    std::vector<int> triangles;
    std::vector<int> faceShaders;
    image::Color radiance;
    int samples;
};

struct InstanceSpec {
    std::string name;
    std::string geometryName;
    std::vector<std::string> shaders;
    bool hasTransform;
    math::Matrix4 transform;
};

struct LightSpec {
    std::string name;
    std::string type;
    std::string geometryName;
    int triangleIndex;
};

struct BenchmarkSceneDescription {
    int resolution;
    int threads;
    core::Options options;
    CameraSpec camera;
    std::vector<ShaderSpec> shaders;
    std::vector<GeometrySpec> geometries;
    std::vector<InstanceSpec> instances;
    std::vector<LightSpec> lights;
};

struct BenchmarkRenderScene {
    BenchmarkSceneDescription description;
    core::Scene scene;
    bool complete = false;
    std::string status;
};

struct BenchmarkAccelerationConfig {
    std::string sceneAccel = "auto";
    std::string geometryAccel = "auto";
};

BenchmarkSceneDescription buildBenchmarkScene(int resolution, int threads);
BenchmarkRenderScene buildBenchmarkRenderScene(int resolution, int threads);
BenchmarkRenderScene buildBenchmarkRenderScene(int resolution,
                                               int threads,
                                               const BenchmarkAccelerationConfig& accelConfig);

}}}  // namespace org::sunflow::benchmark

#endif
