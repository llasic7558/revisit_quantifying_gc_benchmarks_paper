#include "sphere.hpp"

#include "../intersection_state.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../math/ortho_normal_basis.hpp"
#include "../../math/point2.hpp"
#include "../../math/point3.hpp"
#include "../../math/solvers.hpp"
#include "../../math/vector3.hpp"

#include <cmath>

namespace org { namespace sunflow { namespace core { namespace primitive {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kInvPi = 1.0f / kPi;
constexpr float kInvTwoPi = 0.5f / kPi;

}  // namespace

bool Sphere::update(ParameterList& pl, SunflowAPI* api) {
    (void) pl;
    (void) api;
    return true;
}

BoundingBoxPtr Sphere::getWorldBounds(const math::Matrix4* objectToWorld) {
    auto bounds = std::make_shared<math::BoundingBox>(1.0f);
    if (objectToWorld) {
        return objectToWorld->transform(*bounds);
    }
    return bounds;
}

int Sphere::getNumPrimitives() const {
    return 1;
}

float Sphere::getPrimitiveBound(int primID, int i) const {
    (void) primID;
    return (i & 1) == 0 ? -1.0f : 1.0f;
}

void Sphere::intersectPrimitive(Ray& ray, int primID, IntersectionState& state) {
    (void) primID;
    float qa = ray.dx * ray.dx + ray.dy * ray.dy + ray.dz * ray.dz;
    float qb = 2.0f * ((ray.dx * ray.ox) + (ray.dy * ray.oy) + (ray.dz * ray.oz));
    float qc = ((ray.ox * ray.ox) + (ray.oy * ray.oy) + (ray.oz * ray.oz)) - 1.0f;
    std::vector<double> t = math::Solvers::solveQuadric(qa, qb, qc);
    if (t.empty()) {
        return;
    }
    if (t[0] >= ray.getMax() || t[1] <= ray.getMin()) {
        return;
    }
    if (t[0] > ray.getMin()) {
        ray.setMax(static_cast<float>(t[0]));
    } else {
        ray.setMax(static_cast<float>(t[1]));
    }
    state.setIntersection(0, 0.0f, 0.0f);
}

void Sphere::prepareShadingState(ShadingState& state) {
    state.init();
    if (!state.getPoint() || !state.getNormal() || !state.getGeoNormal() || !state.getUV()) {
        return;
    }
    if (state.getRay()) {
        state.getRay()->getPoint(state.getPoint());
    }

    math::Point3 localPoint = state.instance
        ? state.instance->transformWorldToObject(*state.getPoint())
        : *state.getPoint();

    state.getNormal()->set(localPoint.x, localPoint.y, localPoint.z);
    state.getNormal()->normalizeLength();

    float phi = std::atan2(state.getNormal()->y, state.getNormal()->x);
    if (phi < 0.0f) {
        phi += 2.0f * kPi;
    }
    state.getUV()->x = phi * kInvTwoPi;
    state.getUV()->y = std::acos(state.getNormal()->z) * kInvPi;

    math::Vector3 tangent(-2.0f * kPi * state.getNormal()->y,
                           2.0f * kPi * state.getNormal()->x,
                           0.0f);
    if (state.instance) {
        state.setShader(state.instance->getShader(0));
        state.setModifier(state.instance->getModifier(0));
        math::Vector3 worldNormal = state.instance->transformNormalObjectToWorld(*state.getNormal());
        tangent = state.instance->transformVectorObjectToWorld(tangent);
        state.getNormal()->set(worldNormal);
        state.getNormal()->normalizeLength();
    }
    state.getGeoNormal()->set(*state.getNormal());

    if (state.getNormal()) {
        state.setBasis(math::OrthoNormalBasis::makeFromWV(*state.getNormal(), tangent));
    }
}

std::shared_ptr<PrimitiveList> Sphere::getBakingPrimitives() {
    return {};
}

}}}}  // namespace org::sunflow::core::primitive
