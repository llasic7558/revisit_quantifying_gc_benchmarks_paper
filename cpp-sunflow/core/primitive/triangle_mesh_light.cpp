#include "triangle_mesh_light.hpp"

#include "../parameter_list.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../math/math_utils.hpp"
#include "../../math/ortho_normal_basis.hpp"
#include "../../math/point3.hpp"
#include "../../math/vector3.hpp"

#include <algorithm>
#include <cmath>

namespace org { namespace sunflow { namespace core { namespace primitive {

namespace {

constexpr float PI = 3.14159265358979323846f;
constexpr float EPS = 1.0e-6f;

math::Vector3 sub(const math::Point3& a, const math::Point3& b) {
    return math::Vector3(a.x - b.x, a.y - b.y, a.z - b.z);
}

math::Vector3 cross(const math::Vector3& a, const math::Vector3& b) {
    return math::Vector3(a.y * b.z - a.z * b.y,
                         a.z * b.x - a.x * b.z,
                         a.x * b.y - a.y * b.x);
}

bool normalize(math::Vector3& v) {
    return v.normalizeLength() > EPS;
}

bool intersectTriangleKensler(Ray& ray,
                              const math::Point3& p0,
                              const math::Point3& p1,
                              const math::Point3& p2) {
    float ax = p1.x - p0.x;
    float ay = p1.y - p0.y;
    float az = p1.z - p0.z;
    float bx = p0.x - p2.x;
    float by = p0.y - p2.y;
    float bz = p0.z - p2.z;

    float nx = ay * bz - az * by;
    float ny = az * bx - ax * bz;
    float nz = ax * by - ay * bx;
    float det = ray.dot(nx, ny, nz);
    float invDet = 1.0f / det;

    float cx = p0.x - ray.ox;
    float cy = p0.y - ray.oy;
    float cz = p0.z - ray.oz;
    float t = invDet * (nx * cx + ny * cy + nz * cz);
    if (t <= 0.0f) {
        return false;
    }

    float rx = cy * ray.dz - cz * ray.dy;
    float ry = cz * ray.dx - cx * ray.dz;
    float rz = cx * ray.dy - cy * ray.dx;
    float betaRaw = rx * bx + ry * by + rz * bz;
    float beta = invDet * betaRaw;
    if (beta < 0.0f) {
        return false;
    }
    float gammaRaw = rx * ax + ry * ay + rz * az;
    if ((betaRaw + gammaRaw) * det > det * det) {
        return false;
    }
    float gamma = invDet * gammaRaw;
    if (gamma < 0.0f) {
        return false;
    }

    ray.setMax(t - 0.001f);
    return true;
}

}  // namespace

TriangleMeshLight::TriangleMeshLight()
    : TriangleMesh(),
      radiance_(1.0f, 1.0f, 1.0f),
      samples_(4),
      totalArea_(0.0f) {}

bool TriangleMeshLight::update(ParameterList& pl, SunflowAPI* api) {
    if (!TriangleMesh::update(pl, api)) {
        totalArea_ = 0.0f;
        return false;
    }
    radiance_ = pl.getColor("radiance", radiance_);
    samples_ = std::max(1, pl.getInt("samples", samples_));
    updateArea();
    return true;
}

void TriangleMeshLight::getSamples(ShadingState& state) {
    int primitiveCount = getNumPrimitives();
    for (int primID = 0; primID < primitiveCount; ++primID) {
        getSamplesForPrimitive(state, primID);
    }
}

void TriangleMeshLight::getSamplesForPrimitive(ShadingState& state, int primID) {
    auto point = state.getPoint();
    auto normal = state.getNormal();
    auto geoNormal = state.getGeoNormal();
    if (!point || !normal || totalArea_ <= 0.0f) {
        return;
    }
    const math::Vector3& shadingNormal = *normal;
    const math::Vector3& geometricNormal =
        (geoNormal && geoNormal->lengthSquared() > 0.0f) ? *geoNormal : *normal;

    if (primID < 0 || primID >= getNumPrimitives()) {
        return;
    }
    float area = primitiveArea(primID);
    if (area <= 0.0f) {
        return;
    }

    math::Point3 p0 = pointAt(vertexIndex(primID, 0));
    math::Point3 p1 = pointAt(vertexIndex(primID, 1));
    math::Point3 p2 = pointAt(vertexIndex(primID, 2));
    math::Vector3 lightNormal = primitiveNormal(primID);

    math::Vector3 v0 = sub(p0, *point);
    if (math::Vector3::dot(v0, lightNormal) >= 0.0f) {
        return;
    }
    math::Vector3 v1 = sub(p1, *point);
    math::Vector3 v2 = sub(p2, *point);
    if (math::Vector3::dot(v0, shadingNormal) <= 0.0f &&
        math::Vector3::dot(v1, shadingNormal) <= 0.0f &&
        math::Vector3::dot(v2, shadingNormal) <= 0.0f) {
        return;
    }
    if (!normalize(v0) || !normalize(v1) || !normalize(v2)) {
        return;
    }

    float cosGamma = math::Vector3::dot(v2, v0);
    math::Vector3 h(v2.x - cosGamma * v0.x,
                    v2.y - cosGamma * v0.y,
                    v2.z - cosGamma * v0.z);
    float hlen = h.length();
    if (hlen <= EPS) {
        return;
    }
    h.div(hlen);
    math::Vector3 n0 = cross(v0, v1);
    math::Vector3 n1 = cross(v1, v2);
    math::Vector3 n2 = cross(v2, v0);
    float n0len = n0.length();
    float n1len = n1.length();
    float n2len = n2.length();
    if (n0len <= EPS || n1len <= EPS || n2len <= EPS) {
        return;
    }
    n0.div(n0len);
    n1.div(n1len);
    n2.div(n2len);

    float c0 = math::MathUtils::clamp(-math::Vector3::dot(n2, n0), -1.0f, 1.0f);
    float c1 = math::MathUtils::clamp(-math::Vector3::dot(n0, n1), -1.0f, 1.0f);
    float c2 = math::MathUtils::clamp(-math::Vector3::dot(n1, n2), -1.0f, 1.0f);
    float alpha = static_cast<float>(std::acos(static_cast<double>(c0)));
    float beta = static_cast<float>(std::acos(static_cast<double>(c1)));
    float gamma = static_cast<float>(std::acos(static_cast<double>(c2)));
    float solidAngle = alpha + beta + gamma - PI;

    float cosC = math::MathUtils::clamp(math::Vector3::dot(v0, v1), -1.0f, 1.0f);
    float sinAlpha = static_cast<float>(std::sin(static_cast<double>(alpha)));
    float g = sinAlpha * cosC;
    int nSamples = state.getDiffuseDepth() > 0 ? 1 : samples_;
    float scale = solidAngle / static_cast<float>(nSamples);

    for (int s = 0; s < nSamples; ++s) {
        double rand0 = state.getRandom(s, 0, nSamples);
        double rand1 = state.getRandom(s, 1, nSamples);
        float phi = static_cast<float>(rand0) * solidAngle - alpha + PI;
        float sinPhi = static_cast<float>(std::sin(static_cast<double>(phi)));
        float cosPhi = static_cast<float>(std::cos(static_cast<double>(phi)));
        float u = cosPhi + c0;
        float v = sinPhi - g;
        float denom = sinAlpha * (sinPhi * -v - cosPhi * u);
        if (denom == 0.0f) {
            continue;
        }
        float q = (-v + c0 * (cosPhi * -v + sinPhi * u)) / denom;
        float qPerp2 = std::max(0.0f, 1.0f - q * q);
        float qPerp = static_cast<float>(std::sqrt(static_cast<double>(qPerp2)));
        math::Vector3 sampledA(q * v0.x + qPerp * h.x,
                               q * v0.y + qPerp * h.y,
                               q * v0.z + qPerp * h.z);
        float dotB = math::Vector3::dot(sampledA, v1);
        float z = 1.0f - static_cast<float>(rand1) * (1.0f - dotB);
        float zPerp2 = std::max(0.0f, 1.0f - z * z);
        math::Vector3 axis(sampledA.x - dotB * v1.x,
                           sampledA.y - dotB * v1.y,
                           sampledA.z - dotB * v1.z);
        axis.normalize();
        float zPerp = static_cast<float>(std::sqrt(static_cast<double>(zPerp2)));
        math::Vector3 direction(z * v1.x + zPerp * axis.x,
                                z * v1.y + zPerp * axis.y,
                                z * v1.z + zPerp * axis.z);
        float dotShading = math::Vector3::dot(direction, shadingNormal);
        float dotGeo = math::Vector3::dot(direction, geometricNormal);
        float dotLight = math::Vector3::dot(direction, lightNormal);
        if (dotShading <= 0.0f || dotGeo <= 0.0f || dotLight >= 0.0f) {
            continue;
        }

        auto shadowRay = std::make_shared<Ray>(*point, direction);
        if (!intersectTriangleKensler(*shadowRay, p0, p1, p2)) {
            continue;
        }

        auto sampleRadiance = image::Color::mul(scale, radiance_);
        LightSample sample;
        sample.setShadowRay(shadowRay);
        sample.setRadiance(*sampleRadiance, *sampleRadiance);
        sample.traceShadow(state);
        state.addSample(sample);
    }
}

int TriangleMeshLight::getNumSamples() const {
    return samples_ * getNumPrimitives();
}

image::Color TriangleMeshLight::getPower() const {
    return image::Color(radiance_.getR() * totalArea_ * PI,
                        radiance_.getG() * totalArea_ * PI,
                        radiance_.getB() * totalArea_ * PI);
}

void TriangleMeshLight::getPhoton(double randX1,
                                  double randY1,
                                  double randX2,
                                  double randY2,
                                  math::Point3& point,
                                  math::Vector3& direction,
                                  image::Color& power) const {
    int primitiveCount = getNumPrimitives();
    if (primitiveCount <= 0 || totalArea_ <= 0.0f) {
        point.set(0.0f, 0.0f, 0.0f);
        direction.set(0.0f, 0.0f, 1.0f);
        power.set(0.0f, 0.0f, 0.0f);
        return;
    }

    int primID = 0;
    double localRandX1 = randX1;
    if (primitiveCount > 1) {
        double pick = randX1 * static_cast<double>(totalArea_);
        double start = 0.0;
        double end = 0.0;
        for (int i = 0; i < primitiveCount; ++i) {
            start = end;
            end += static_cast<double>(primitiveArea(i));
            if (pick < end || i == primitiveCount - 1) {
                primID = i;
                double width = end - start;
                localRandX1 = width > 0.0 ? (pick - start) / width : 0.0;
                break;
            }
        }
    }

    getPhotonForPrimitive(primID, localRandX1, randY1, randX2, randY2, point, direction, power);
}

void TriangleMeshLight::getPhotonForPrimitive(int primID,
                                              double randX1,
                                              double randY1,
                                              double randX2,
                                              double randY2,
                                              math::Point3& point,
                                              math::Vector3& direction,
                                              image::Color& power) const {
    if (primID < 0 || primID >= getNumPrimitives()) {
        point.set(0.0f, 0.0f, 0.0f);
        direction.set(0.0f, 0.0f, 1.0f);
        power.set(0.0f, 0.0f, 0.0f);
        return;
    }
    math::Point3 p0 = pointAt(vertexIndex(primID, 0));
    math::Point3 p1 = pointAt(vertexIndex(primID, 1));
    math::Point3 p2 = pointAt(vertexIndex(primID, 2));
    math::Vector3 normal = primitiveNormal(primID);
    float su = static_cast<float>(std::sqrt(std::max(0.0, 1.0 - randX2)));
    float b1 = static_cast<float>(randY2) * su;
    float b2 = 1.0f - su;
    float b0 = 1.0f - b1 - b2;
    point.set(b0 * p0.x + b1 * p1.x + b2 * p2.x + 0.001f * normal.x,
              b0 * p0.y + b1 * p1.y + b2 * p2.y + 0.001f * normal.y,
              b0 * p0.z + b1 * p1.z + b2 * p2.z + 0.001f * normal.z);

    float phi = 2.0f * PI * static_cast<float>(randX1);
    float r = static_cast<float>(std::sqrt(std::max(0.0, randY1)));
    float z = static_cast<float>(std::sqrt(std::max(0.0, 1.0 - randY1)));
    math::Vector3 local(std::cos(phi) * r, std::sin(phi) * r, z);
    auto basis = math::OrthoNormalBasis::makeFromW(normal);
    auto world = basis->transform(local);
    direction.set(*world);

    power.set(radiance_);
    power.mul(primitiveArea(primID) * PI);
}

ColorPtr TriangleMeshLight::getRadiance(ShadingState& state) {
    if (!state.includeLights) {
        return image::Color::black();
    }
    state.faceforward();
    return state.isBehind() ? image::Color::black() : radiance_.copy();
}

void TriangleMeshLight::scatterPhoton(ShadingState& state, ColorPtr power) {
    (void) state;
    (void) power;
}

const image::Color& TriangleMeshLight::radiance() const {
    return radiance_;
}

float TriangleMeshLight::totalArea() const {
    return totalArea_;
}

int TriangleMeshLight::sampleCount() const {
    return samples_;
}

image::Color TriangleMeshLight::getPowerForPrimitive(int primID) const {
    if (primID < 0 || primID >= getNumPrimitives()) {
        return image::Color();
    }
    float area = primitiveArea(primID);
    return image::Color(radiance_.getR() * area * PI,
                        radiance_.getG() * area * PI,
                        radiance_.getB() * area * PI);
}

void TriangleMeshLight::updateArea() {
    totalArea_ = 0.0f;
    int primitiveCount = getNumPrimitives();
    for (int primID = 0; primID < primitiveCount; ++primID) {
        totalArea_ += primitiveArea(primID);
    }
}

TriangleMeshLightSource::TriangleMeshLightSource(std::shared_ptr<TriangleMeshLight> light, int primID)
    : light_(std::move(light)), primID_(primID) {}

bool TriangleMeshLightSource::update(ParameterList& pl, SunflowAPI* api) {
    (void) pl;
    (void) api;
    return light_ != nullptr;
}

void TriangleMeshLightSource::getSamples(ShadingState& state) {
    if (light_) {
        light_->getSamplesForPrimitive(state, primID_);
    }
}

int TriangleMeshLightSource::getNumSamples() const {
    return light_ ? light_->sampleCount() : 0;
}

image::Color TriangleMeshLightSource::getPower() const {
    return light_ ? light_->getPowerForPrimitive(primID_) : image::Color();
}

void TriangleMeshLightSource::getPhoton(double randX1,
                                        double randY1,
                                        double randX2,
                                        double randY2,
                                        math::Point3& point,
                                        math::Vector3& direction,
                                        image::Color& power) const {
    if (!light_) {
        point.set(0.0f, 0.0f, 0.0f);
        direction.set(0.0f, 0.0f, 1.0f);
        power.set(0.0f, 0.0f, 0.0f);
        return;
    }
    light_->getPhotonForPrimitive(primID_, randX1, randY1, randX2, randY2, point, direction, power);
}

}}}}  // namespace org::sunflow::core::primitive
