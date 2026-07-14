#include "core/primitive/sphere.hpp"
#include "core/accel/null_accelerator.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "render_object_map.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using org::sunflow::core::IntersectionState;
using org::sunflow::core::ParameterList;
using org::sunflow::core::Ray;
using org::sunflow::core::Shader;
using org::sunflow::core::accel::NullAccelerator;
using org::sunflow::core::primitive::Sphere;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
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

}  // namespace

int main() {
    Sphere sphere;
    org::sunflow::core::ParameterList params;
    require(sphere.update(params, nullptr), "Sphere update");
    require(sphere.getNumPrimitives() == 1, "Sphere primitive count");
    require(close(sphere.getPrimitiveBound(0, 0), -1.0f), "Sphere min x bound");
    require(close(sphere.getPrimitiveBound(0, 5), 1.0f), "Sphere max z bound");

    auto bounds = sphere.getWorldBounds(nullptr);
    require(close(bounds->getBound(0), -1.0f) && close(bounds->getBound(1), 1.0f),
            "Sphere world x bounds");
    require(close(bounds->getBound(4), -1.0f) && close(bounds->getBound(5), 1.0f),
            "Sphere world z bounds");

    Ray hitRay(0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    IntersectionState hitState;
    hitState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    sphere.intersectPrimitive(hitRay, 0, hitState);
    require(hitState.hit(), "Sphere front hit");
    require(hitState.id == 0, "Sphere hit primitive id");
    require(close(hitRay.getMax(), 2.0f), "Sphere front hit distance");

    Ray insideRay(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    IntersectionState insideState;
    insideState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    sphere.intersectPrimitive(insideRay, 0, insideState);
    require(insideState.hit(), "Sphere inside hit");
    require(close(insideRay.getMax(), 1.0f), "Sphere inside exit distance");

    Ray missRay(0.0f, 0.0f, -3.0f, 0.0f, 1.0f, 0.0f);
    IntersectionState missState;
    missState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    sphere.intersectPrimitive(missRay, 0, missState);
    require(!missState.hit(), "Sphere miss");

    NullAccelerator accel;
    accel.build(sphere);
    Ray accelRay(0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    IntersectionState accelState;
    accelState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    accel.intersect(accelRay, accelState);
    require(accelState.hit(), "NullAccelerator delegates to Sphere");
    require(close(accelRay.getMax(), 2.0f), "NullAccelerator Sphere distance");

    require(sphere.getBakingPrimitives() == nullptr, "Sphere no baking primitives");

    auto geometry = std::make_shared<org::sunflow::core::Geometry>(
        std::make_shared<Sphere>());
    auto instance = std::make_shared<org::sunflow::core::Instance>();
    auto shader = std::make_shared<TestShader>();
    instance->setGeometry(geometry);
    instance->addShader(shader);

    Ray shadeRay(0.0f, 0.0f, -3.0f, 0.0f, 0.0f, 1.0f);
    IntersectionState shadeIstate;
    instance->intersect(shadeRay, shadeIstate);
    require(shadeIstate.hit(), "Sphere shading setup hit");
    auto shadeState = org::sunflow::core::ShadingState::createState(
        &shadeIstate, 0.0f, 0.0f, std::make_shared<Ray>(shadeRay), 0, nullptr);
    instance->prepareShadingState(*shadeState);
    require(shadeState->getPoint() != nullptr, "Sphere shading point initialized");
    require(close(shadeState->getPoint()->z, -1.0f), "Sphere shading point");
    require(close(shadeState->getNormal()->x, 0.0f), "Sphere normal x");
    require(close(shadeState->getNormal()->y, 0.0f), "Sphere normal y");
    require(close(shadeState->getNormal()->z, -1.0f), "Sphere normal z");
    require(close(shadeState->getGeoNormal()->z, -1.0f), "Sphere geo normal z");
    require(close(shadeState->getUV()->x, 0.0f), "Sphere uv x");
    require(close(shadeState->getUV()->y, 1.0f), "Sphere uv y");
    require(shadeState->getShader() == shader.get(), "Sphere shader binding");
    require(shadeState->getBasis() != nullptr, "Sphere basis");
    require(std::isnan(shadeState->getCosND()), "Sphere cosND unset before shader faceforward");
    require(!shadeState->isBehind(), "Sphere front face");

    return 0;
}
