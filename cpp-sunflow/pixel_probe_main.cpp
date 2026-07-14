#define private public
#define protected public
#include "benchmark_scene.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/primitive/triangle_mesh_light.hpp"
#include "core/shader/diffuse_shader.hpp"
#include "core/shading_state.hpp"
#include "math/math_utils.hpp"
#undef protected
#undef private

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

namespace {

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

int clampInt(int value, int minValue, int maxValue) {
    if (value < minValue) {
        return minValue;
    }
    if (value > maxValue) {
        return maxValue;
    }
    return value;
}

struct IntersectProbe {
    bool hit = false;
    float det = 0.0f;
    float t = 0.0f;
    float betaRaw = 0.0f;
    float gammaRaw = 0.0f;
    float beta = 0.0f;
    float gamma = 0.0f;
};

struct LightSampleProbe {
    bool valid = false;
    bool facing = false;
    int primID = -1;
    int sampleIndex = -1;
    int nSamples = 0;
    double rand0 = 0.0;
    double rand1 = 0.0;
    org::sunflow::math::Vector3 v0;
    org::sunflow::math::Vector3 v1;
    org::sunflow::math::Vector3 v2;
    org::sunflow::math::Vector3 h;
    org::sunflow::math::Vector3 n0;
    org::sunflow::math::Vector3 n1;
    org::sunflow::math::Vector3 n2;
    float c0 = 0.0f;
    float c1 = 0.0f;
    float c2 = 0.0f;
    float alpha = 0.0f;
    float beta = 0.0f;
    float gamma = 0.0f;
    float solidAngle = 0.0f;
    float cosC = 0.0f;
    float sinAlpha = 0.0f;
    float g = 0.0f;
    float phi = 0.0f;
    float q = 0.0f;
    float qPerp = 0.0f;
    float dotB = 0.0f;
    float z = 0.0f;
    float zPerp = 0.0f;
    float dotShading = 0.0f;
    float dotGeo = 0.0f;
    float dotLight = 0.0f;
    org::sunflow::math::Vector3 sampledA;
    org::sunflow::math::Vector3 axis;
    org::sunflow::math::Vector3 direction;
    IntersectProbe intersect;
};

IntersectProbe probeIntersectTriangleKensler(org::sunflow::core::Ray ray,
                                             const org::sunflow::math::Point3& p0,
                                             const org::sunflow::math::Point3& p1,
                                             const org::sunflow::math::Point3& p2) {
    IntersectProbe probe;
    float ax = p1.x - p0.x;
    float ay = p1.y - p0.y;
    float az = p1.z - p0.z;
    float bx = p0.x - p2.x;
    float by = p0.y - p2.y;
    float bz = p0.z - p2.z;

    float nx = ay * bz - az * by;
    float ny = az * bx - ax * bz;
    float nz = ax * by - ay * bx;
    probe.det = ray.dot(nx, ny, nz);
    float invDet = 1.0f / probe.det;

    float cx = p0.x - ray.ox;
    float cy = p0.y - ray.oy;
    float cz = p0.z - ray.oz;
    probe.t = invDet * (nx * cx + ny * cy + nz * cz);
    if (probe.t <= 0.0f) {
        return probe;
    }

    float rx = cy * ray.dz - cz * ray.dy;
    float ry = cz * ray.dx - cx * ray.dz;
    float rz = cx * ray.dy - cy * ray.dx;
    probe.betaRaw = rx * bx + ry * by + rz * bz;
    probe.beta = invDet * probe.betaRaw;
    if (probe.beta < 0.0f) {
        return probe;
    }
    probe.gammaRaw = rx * ax + ry * ay + rz * az;
    if ((probe.betaRaw + probe.gammaRaw) * probe.det > probe.det * probe.det) {
        return probe;
    }
    probe.gamma = invDet * probe.gammaRaw;
    if (probe.gamma < 0.0f) {
        return probe;
    }

    probe.hit = true;
    return probe;
}

LightSampleProbe probeLightSample(
    const org::sunflow::core::primitive::TriangleMeshLightSource& source,
    const org::sunflow::core::ShadingState& state,
    int sampleIndex) {
    using org::sunflow::math::Vector3;
    namespace MathUtils = org::sunflow::math::MathUtils;

    constexpr float kPi = 3.14159265358979323846f;

    LightSampleProbe probe;
    probe.sampleIndex = sampleIndex;
    if (!source.light_ || !state.getPoint() || !state.getNormal()) {
        return probe;
    }

    const auto& light = *source.light_;
    probe.primID = source.primID_;
    probe.nSamples = state.getDiffuseDepth() > 0 ? 1 : light.samples_;

    auto point = state.getPoint();
    auto normal = state.getNormal();
    auto geoNormal = state.getGeoNormal();
    Vector3 shadingNormal(*normal);
    Vector3 geometricNormal =
        (geoNormal && geoNormal->lengthSquared() > 0.0f) ? *geoNormal : *normal;

    auto p0 = light.pointAt(light.vertexIndex(source.primID_, 0));
    auto p1 = light.pointAt(light.vertexIndex(source.primID_, 1));
    auto p2 = light.pointAt(light.vertexIndex(source.primID_, 2));
    auto lightNormal = light.primitiveNormal(source.primID_);

    probe.v0.set(p0.x - point->x, p0.y - point->y, p0.z - point->z);
    probe.v1.set(p1.x - point->x, p1.y - point->y, p1.z - point->z);
    probe.v2.set(p2.x - point->x, p2.y - point->y, p2.z - point->z);
    probe.v0.normalize();
    probe.v1.normalize();
    probe.v2.normalize();

    float cosGamma = Vector3::dot(probe.v2, probe.v0);
    probe.h.set(probe.v2.x - cosGamma * probe.v0.x,
                probe.v2.y - cosGamma * probe.v0.y,
                probe.v2.z - cosGamma * probe.v0.z);
    float hlen = probe.h.length();
    if (hlen <= 1.0e-6f) {
        return probe;
    }
    probe.h.div(hlen);

    probe.n0 = *Vector3::cross(probe.v0, probe.v1, std::make_shared<Vector3>());
    probe.n1 = *Vector3::cross(probe.v1, probe.v2, std::make_shared<Vector3>());
    probe.n2 = *Vector3::cross(probe.v2, probe.v0, std::make_shared<Vector3>());
    float n0len = probe.n0.length();
    float n1len = probe.n1.length();
    float n2len = probe.n2.length();
    if (n0len <= 1.0e-6f || n1len <= 1.0e-6f || n2len <= 1.0e-6f) {
        return probe;
    }
    probe.n0.div(n0len);
    probe.n1.div(n1len);
    probe.n2.div(n2len);

    probe.c0 = MathUtils::clamp(-Vector3::dot(probe.n2, probe.n0), -1.0f, 1.0f);
    probe.c1 = MathUtils::clamp(-Vector3::dot(probe.n0, probe.n1), -1.0f, 1.0f);
    probe.c2 = MathUtils::clamp(-Vector3::dot(probe.n1, probe.n2), -1.0f, 1.0f);
    probe.alpha = static_cast<float>(std::acos(probe.c0));
    probe.beta = static_cast<float>(std::acos(probe.c1));
    probe.gamma = static_cast<float>(std::acos(probe.c2));
    probe.solidAngle = probe.alpha + probe.beta + probe.gamma - kPi;
    probe.cosC = MathUtils::clamp(Vector3::dot(probe.v0, probe.v1), -1.0f, 1.0f);
    probe.sinAlpha = static_cast<float>(std::sin(probe.alpha));
    probe.g = probe.sinAlpha * probe.cosC;

    probe.rand0 = state.getRandom(sampleIndex, 0, probe.nSamples);
    probe.rand1 = state.getRandom(sampleIndex, 1, probe.nSamples);
    probe.phi = static_cast<float>(probe.rand0) * probe.solidAngle - probe.alpha + kPi;
    float sinPhi = static_cast<float>(std::sin(probe.phi));
    float cosPhi = static_cast<float>(std::cos(probe.phi));
    float u = cosPhi + probe.c0;
    float v = sinPhi - probe.g;
    float denom = probe.sinAlpha * (sinPhi * -v - cosPhi * u);
    probe.q = (-v + probe.c0 * (cosPhi * -v + sinPhi * u)) / denom;
    float qPerp2 = std::max(0.0f, 1.0f - probe.q * probe.q);
    probe.qPerp = static_cast<float>(std::sqrt(qPerp2));
    probe.sampledA.set(probe.q * probe.v0.x + probe.qPerp * probe.h.x,
                       probe.q * probe.v0.y + probe.qPerp * probe.h.y,
                       probe.q * probe.v0.z + probe.qPerp * probe.h.z);
    probe.dotB = probe.sampledA.dot(probe.v1.x, probe.v1.y, probe.v1.z);
    probe.z = 1.0f - static_cast<float>(probe.rand1) * (1.0f - probe.dotB);
    float zPerp2 = std::max(0.0f, 1.0f - probe.z * probe.z);
    probe.axis.set(probe.sampledA.x - probe.dotB * probe.v1.x,
                   probe.sampledA.y - probe.dotB * probe.v1.y,
                   probe.sampledA.z - probe.dotB * probe.v1.z);
    probe.axis.normalize();
    probe.zPerp = static_cast<float>(std::sqrt(zPerp2));
    probe.direction.set(probe.z * probe.v1.x + probe.zPerp * probe.axis.x,
                        probe.z * probe.v1.y + probe.zPerp * probe.axis.y,
                        probe.z * probe.v1.z + probe.zPerp * probe.axis.z);
    probe.dotShading = Vector3::dot(probe.direction, shadingNormal);
    probe.dotGeo = Vector3::dot(probe.direction, geometricNormal);
    probe.dotLight = Vector3::dot(probe.direction, lightNormal);
    probe.facing = probe.dotShading > 0.0f && probe.dotGeo > 0.0f && probe.dotLight < 0.0f;
    if (!probe.facing) {
        return probe;
    }

    org::sunflow::core::Ray shadowRay(*point, probe.direction);
    probe.intersect = probeIntersectTriangleKensler(shadowRay, p0, p1, p2);
    probe.valid = probe.intersect.hit;
    return probe;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: cpp_sunflow_pixel_probe <x> <y> [sample_i [rx ry [light_index light_sample]]]\n";
        return 1;
    }

    const int x = std::atoi(argv[1]);
    const int y = std::atoi(argv[2]);
    constexpr int kResolution = 1024;

    auto renderScene = org::sunflow::benchmark::buildBenchmarkRenderScene(kResolution, 1);
    renderScene.scene.render(renderScene.description.options, nullptr, nullptr);
    auto camera = renderScene.scene.getCamera();
    if (!camera) {
        std::cerr << "camera missing\n";
        return 2;
    }

    const int sampleI = argc >= 4 ? std::atoi(argv[3]) : 0;
    const float rx = argc >= 6 ? std::strtof(argv[4], nullptr)
                               : static_cast<float>(clampInt(x, 0, kResolution - 1)) + 0.5f;
    const float ry = argc >= 6 ? std::strtof(argv[5], nullptr)
                               : static_cast<float>(clampInt(y, 0, kResolution - 1)) + 0.5f;
    auto ray = camera->getRay(rx, ry, kResolution, kResolution, 0.0, 0.0, 0.0);
    if (!ray) {
        std::cerr << "ray generation failed\n";
        return 3;
    }

    org::sunflow::core::IntersectionState istate;
    auto shaded = renderScene.scene.getRadiance(istate, rx, ry, 0.0, 0.0, 0.0, sampleI);
    if (!shaded || !shaded->instance) {
        std::cout << "pixel (" << x << "," << y << ") miss\n";
        return 0;
    }

    std::cout << "pixel (" << x << "," << y << ")\n";
    std::cout << "  sample: i=" << sampleI << " rx=" << rx << " ry=" << ry << "\n";
    std::cout << "  instance: " << instanceNameFor(renderScene, shaded->instance) << "\n";
    std::cout << "  primitive: " << shaded->primitiveID << "\n";
    std::cout << "  barycentric: u=" << shaded->hitU << " v=" << shaded->hitV << "\n";
    std::cout << "  depths: diffuse=" << shaded->getDiffuseDepth()
              << " reflection=" << shaded->getReflectionDepth()
              << " refraction=" << shaded->getRefractionDepth() << "\n";
    std::cout << "  behind: " << (shaded->isBehind() ? "true" : "false") << "\n";
    std::cout << "  light_samples: " << shaded->getLightSamples().size() << "\n";
    if (shaded->getResult()) {
        std::cout << "  result: " << shaded->getResult()->getR() << ", "
                  << shaded->getResult()->getG() << ", "
                  << shaded->getResult()->getB() << "\n";
    }
    if (auto* diffuse = dynamic_cast<org::sunflow::core::shader::DiffuseShader*>(shaded->getShader())) {
        org::sunflow::image::Color direct(0.0f);
        if (shaded->getNormal()) {
            for (const auto& sample : shaded->getLightSamples()) {
                if (sample.shadowDiffuse) {
                    direct.madd(sample.dot(*shaded->getNormal()), *sample.shadowDiffuse);
                }
            }
            direct.mul(diffuse->diffuse());
            direct.mul(0.31830987f);
            std::cout << "  direct_diffuse: " << direct.getR() << ", "
                      << direct.getG() << ", " << direct.getB() << "\n";
            if (shaded->getResult()) {
                org::sunflow::image::Color gi(*shaded->getResult());
                gi.sub(direct);
                std::cout << "  residual_gi: " << gi.getR() << ", "
                          << gi.getG() << ", " << gi.getB() << "\n";
            }
        }
    }
    if (shaded->getPoint()) {
        std::cout << "  point: " << shaded->getPoint()->x << ", "
                  << shaded->getPoint()->y << ", " << shaded->getPoint()->z << "\n";
    }
    if (shaded->getNormal()) {
        std::cout << "  normal: " << shaded->getNormal()->x << ", "
                  << shaded->getNormal()->y << ", " << shaded->getNormal()->z << "\n";
    }
    if (shaded->getGeoNormal()) {
        std::cout << "  geo_normal: " << shaded->getGeoNormal()->x << ", "
                  << shaded->getGeoNormal()->y << ", " << shaded->getGeoNormal()->z << "\n";
    }
    if (shaded->getUV()) {
        std::cout << "  uv: " << shaded->getUV()->x << ", " << shaded->getUV()->y << "\n";
    }

    if (argc >= 8) {
        int lightIndex = std::atoi(argv[6]);
        int lightSample = std::atoi(argv[7]);
        const auto& lights = renderScene.scene.getLightList();
        if (lightIndex >= 0 && lightIndex < static_cast<int>(lights.size())) {
            if (auto* source =
                    dynamic_cast<org::sunflow::core::primitive::TriangleMeshLightSource*>(
                        lights[static_cast<std::size_t>(lightIndex)].get())) {
                auto probe = probeLightSample(*source, *shaded, lightSample);
                std::cout << std::setprecision(12);
                std::cout << "  light_probe: light_index=" << lightIndex
                          << " primID=" << probe.primID
                          << " s=" << lightSample
                          << " nSamples=" << probe.nSamples << "\n";
                std::cout << "    randoms: " << probe.rand0 << ", " << probe.rand1 << "\n";
                std::cout << "    v0: " << probe.v0.x << ", " << probe.v0.y << ", " << probe.v0.z << "\n";
                std::cout << "    v1: " << probe.v1.x << ", " << probe.v1.y << ", " << probe.v1.z << "\n";
                std::cout << "    v2: " << probe.v2.x << ", " << probe.v2.y << ", " << probe.v2.z << "\n";
                std::cout << "    h: " << probe.h.x << ", " << probe.h.y << ", " << probe.h.z << "\n";
                std::cout << "    n0: " << probe.n0.x << ", " << probe.n0.y << ", " << probe.n0.z << "\n";
                std::cout << "    n1: " << probe.n1.x << ", " << probe.n1.y << ", " << probe.n1.z << "\n";
                std::cout << "    n2: " << probe.n2.x << ", " << probe.n2.y << ", " << probe.n2.z << "\n";
                std::cout << "    c/angles: c0=" << probe.c0
                          << " c1=" << probe.c1
                          << " c2=" << probe.c2
                          << " alpha=" << probe.alpha
                          << " beta=" << probe.beta
                          << " gamma=" << probe.gamma
                          << " solidAngle=" << probe.solidAngle << "\n";
                std::cout << "    cosC/sinAlpha/g: " << probe.cosC << ", "
                          << probe.sinAlpha << ", " << probe.g << "\n";
                std::cout << "    phi/q/qPerp: " << probe.phi << ", "
                          << probe.q << ", " << probe.qPerp << "\n";
                std::cout << "    dotB/z/zPerp: " << probe.dotB << ", "
                          << probe.z << ", " << probe.zPerp << "\n";
                std::cout << "    sampledA: " << probe.sampledA.x << ", "
                          << probe.sampledA.y << ", " << probe.sampledA.z << "\n";
                std::cout << "    axis: " << probe.axis.x << ", "
                          << probe.axis.y << ", " << probe.axis.z << "\n";
                std::cout << "    direction: " << probe.direction.x << ", "
                          << probe.direction.y << ", " << probe.direction.z << "\n";
                std::cout << "    dots: shading=" << probe.dotShading
                          << " geo=" << probe.dotGeo
                          << " light=" << probe.dotLight << "\n";
                std::cout << "    intersect: hit=" << (probe.intersect.hit ? "true" : "false")
                          << " det=" << probe.intersect.det
                          << " t=" << probe.intersect.t
                          << " betaRaw=" << probe.intersect.betaRaw
                          << " gammaRaw=" << probe.intersect.gammaRaw
                          << " beta=" << probe.intersect.beta
                          << " gamma=" << probe.intersect.gamma << "\n";
            }
        }
    }

    return 0;
}
