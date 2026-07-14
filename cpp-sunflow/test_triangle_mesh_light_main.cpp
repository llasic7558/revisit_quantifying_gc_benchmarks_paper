#include "core/intersection_state.hpp"
#include "core/parameter_list.hpp"
#include "core/primitive/triangle_mesh_light.hpp"
#include "core/ray.hpp"
#include "core/shader/diffuse_shader.hpp"
#include "core/shading_state.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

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

org::sunflow::core::ParameterList makeLightParams() {
    org::sunflow::core::ParameterList pl;
    pl.addPoints("points", org::sunflow::core::ParameterList::InterpolationType::Vertex,
                 {-1.0f, -1.0f, 1.0f,
                   1.0f, -1.0f, 1.0f,
                  -1.0f,  1.0f, 1.0f});
    pl.addIntegerArray("triangles", {0, 2, 1});
    pl.addColor("radiance", org::sunflow::image::Color(2.0f, 3.0f, 4.0f));
    pl.addInteger("samples", 2);
    return pl;
}

org::sunflow::core::ParameterList makeTwoTriangleLightParams() {
    org::sunflow::core::ParameterList pl;
    pl.addPoints("points", org::sunflow::core::ParameterList::InterpolationType::Vertex,
                 {-1.0f, -1.0f, 1.0f,
                   1.0f, -1.0f, 1.0f,
                   1.0f,  1.0f, 1.0f,
                  -1.0f,  1.0f, 1.0f});
    pl.addIntegerArray("triangles", {0, 2, 1, 2, 0, 3});
    pl.addColor("radiance", org::sunflow::image::Color(1.0f, 1.0f, 1.0f));
    pl.addInteger("samples", 2);
    return pl;
}

}  // namespace

int main() {
    org::sunflow::core::primitive::TriangleMeshLight light;
    auto pl = makeLightParams();
    require(light.update(pl, nullptr), "TriangleMeshLight update");
    require(light.getNumPrimitives() == 1, "TriangleMeshLight primitive count");
    require(light.getNumSamples() == 2, "TriangleMeshLight sample count");
    require(close(light.totalArea(), 2.0f), "TriangleMeshLight area");
    require(close(light.radiance().getR(), 2.0f), "TriangleMeshLight radiance r");
    require(close(light.radiance().getG(), 3.0f), "TriangleMeshLight radiance g");
    require(close(light.radiance().getB(), 4.0f), "TriangleMeshLight radiance b");

    auto power = light.getPower();
    require(close(power.getR(), 4.0f * 3.14159265f), "TriangleMeshLight power r");
    require(close(power.getG(), 6.0f * 3.14159265f), "TriangleMeshLight power g");
    require(close(power.getB(), 8.0f * 3.14159265f), "TriangleMeshLight power b");
    auto sourceLight = std::make_shared<org::sunflow::core::primitive::TriangleMeshLight>();
    auto sourceParams = makeLightParams();
    require(sourceLight->update(sourceParams, nullptr), "TriangleMeshLightSource light update");
    org::sunflow::core::primitive::TriangleMeshLightSource source(sourceLight, 0);
    require(source.getNumSamples() == 2, "TriangleMeshLightSource sample count");
    auto sourcePower = source.getPower();
    require(close(sourcePower.getR(), power.getR()), "TriangleMeshLightSource power r");
    require(close(sourcePower.getG(), power.getG()), "TriangleMeshLightSource power g");
    require(close(sourcePower.getB(), power.getB()), "TriangleMeshLightSource power b");

    org::sunflow::math::Point3 photonPoint;
    org::sunflow::math::Vector3 photonDirection;
    org::sunflow::image::Color photonPower;
    light.getPhotonForPrimitive(0, 0.25, 0.75, 0.5, 0.25, photonPoint, photonDirection, photonPower);
    require(photonPoint.z < 1.0f, "TriangleMeshLight photon starts off emitting side");
    require(photonDirection.z < 0.0f, "TriangleMeshLight photon direction follows light normal");
    require(close(photonPower.getR(), power.getR()), "TriangleMeshLight photon power r");
    org::sunflow::math::Point3 sourcePhotonPoint;
    org::sunflow::math::Vector3 sourcePhotonDirection;
    org::sunflow::image::Color sourcePhotonPower;
    source.getPhoton(0.25, 0.75, 0.5, 0.25,
                     sourcePhotonPoint, sourcePhotonDirection, sourcePhotonPower);
    require(close(sourcePhotonPoint.x, photonPoint.x), "TriangleMeshLightSource photon point x");
    require(close(sourcePhotonPoint.y, photonPoint.y), "TriangleMeshLightSource photon point y");
    require(close(sourcePhotonPoint.z, photonPoint.z), "TriangleMeshLightSource photon point z");
    require(close(sourcePhotonDirection.z, photonDirection.z), "TriangleMeshLightSource photon direction z");
    require(close(sourcePhotonPower.getR(), photonPower.getR()), "TriangleMeshLightSource photon power r");

    org::sunflow::core::primitive::TriangleMeshLight multiLight;
    auto multiParams = makeTwoTriangleLightParams();
    require(multiLight.update(multiParams, nullptr), "TriangleMeshLight multi update");
    require(multiLight.getNumPrimitives() == 2, "TriangleMeshLight multi primitive count");
    org::sunflow::math::Point3 combinedPhotonPoint;
    org::sunflow::math::Vector3 combinedPhotonDirection;
    org::sunflow::image::Color combinedPhotonPower;
    multiLight.getPhoton(0.75, 0.30, 0.36, 0.40,
                         combinedPhotonPoint, combinedPhotonDirection, combinedPhotonPower);
    org::sunflow::math::Point3 primitivePhotonPoint;
    org::sunflow::math::Vector3 primitivePhotonDirection;
    org::sunflow::image::Color primitivePhotonPower;
    multiLight.getPhotonForPrimitive(1, 0.50, 0.30, 0.36, 0.40,
                                     primitivePhotonPoint, primitivePhotonDirection, primitivePhotonPower);
    require(close(combinedPhotonPoint.x, primitivePhotonPoint.x),
            "TriangleMeshLight multi photon point x remaps local rand");
    require(close(combinedPhotonPoint.y, primitivePhotonPoint.y),
            "TriangleMeshLight multi photon point y remaps local rand");
    require(close(combinedPhotonPoint.z, primitivePhotonPoint.z),
            "TriangleMeshLight multi photon point z remaps local rand");
    require(close(combinedPhotonDirection.x, primitivePhotonDirection.x),
            "TriangleMeshLight multi photon direction x remaps local rand");
    require(close(combinedPhotonDirection.y, primitivePhotonDirection.y),
            "TriangleMeshLight multi photon direction y remaps local rand");
    require(close(combinedPhotonDirection.z, primitivePhotonDirection.z),
            "TriangleMeshLight multi photon direction z remaps local rand");
    require(close(combinedPhotonPower.getR(), primitivePhotonPower.getR()),
            "TriangleMeshLight multi photon power r");

    org::sunflow::core::IntersectionState istate;
    auto ray = std::make_shared<org::sunflow::core::Ray>(
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    auto state = org::sunflow::core::ShadingState::createState(
        &istate, 0.0f, 0.0f, ray, 0, nullptr);
    state->init();
    state->getPoint()->set(0.0f, 0.0f, 0.0f);
    state->getNormal()->set(0.0f, 0.0f, 1.0f);
    light.getSamples(*state);
    require(state->getLightSamples().size() == 2, "TriangleMeshLight adds configured samples");
    const auto& sample = state->getLightSamples().front();
    require(sample.isValid(), "TriangleMeshLight sample valid");
    require(sample.diffuseR > 0.0f, "TriangleMeshLight sample diffuse r");
    require(close(sample.dotNL, 0.0f), "TriangleMeshLight sample leaves dot cache unset");
    require(sample.dot(*state->getNormal()) > 0.0f, "TriangleMeshLight sample direction faces shading normal");
    require(!close(state->getLightSamples()[0].directionX, state->getLightSamples()[1].directionX) ||
            !close(state->getLightSamples()[0].directionY, state->getLightSamples()[1].directionY),
            "TriangleMeshLight samples different points");

    org::sunflow::core::shader::DiffuseShader diffuse(
        org::sunflow::image::Color(0.5f, 0.25f, 1.0f));
    auto shaded = diffuse.getRadiance(*state);
    require(shaded->getR() > 0.0f, "TriangleMeshLight drives diffuse r");
    require(shaded->getG() > 0.0f, "TriangleMeshLight drives diffuse g");
    require(shaded->getB() > 0.0f, "TriangleMeshLight drives diffuse b");

    auto visible = light.getRadiance(*state);
    require(close(visible->getR(), 2.0f), "TriangleMeshLight visible radiance r");
    require(close(visible->getG(), 3.0f), "TriangleMeshLight visible radiance g");
    require(close(visible->getB(), 4.0f), "TriangleMeshLight visible radiance b");
    return 0;
}
