#include "core/primitive/triangle_mesh.hpp"
#include "core/intersection_state.hpp"
#include "core/parameter_list.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"
#include "math/matrix4.hpp"
#include "math/ortho_normal_basis.hpp"
#include "render_object_map.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using org::sunflow::core::IntersectionState;
using org::sunflow::core::ParameterList;
using org::sunflow::core::Ray;
using org::sunflow::core::Shader;
using org::sunflow::core::primitive::TriangleMesh;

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

ParameterList makeTriangleParams() {
    ParameterList pl;
    pl.addPoints("points", ParameterList::InterpolationType::Vertex,
                 {0.0f, 0.0f, 0.0f,
                  1.0f, 0.0f, 0.0f,
                  0.0f, 1.0f, 0.0f});
    pl.addIntegerArray("triangles", {0, 1, 2});
    pl.addVectors("normals", ParameterList::InterpolationType::Vertex,
                  {0.0f, 0.0f, 1.0f,
                   0.0f, 0.0f, 1.0f,
                   0.0f, 0.0f, 1.0f});
    pl.addTexCoords("uvs", ParameterList::InterpolationType::Vertex,
                    {0.0f, 0.0f,
                     1.0f, 0.0f,
                     0.0f, 1.0f});
    pl.addIntegerArray("faceshaders", {1});
    return pl;
}

ParameterList makeFaceVaryingParams() {
    ParameterList pl;
    pl.addPoints("points", ParameterList::InterpolationType::Vertex,
                 {0.0f, 0.0f, 0.0f,
                  1.0f, 0.0f, 0.0f,
                  0.0f, 1.0f, 0.0f});
    pl.addIntegerArray("triangles", {0, 1, 2});
    pl.addVectors("normals", ParameterList::InterpolationType::FaceVarying,
                  {0.0f, 0.0f, 1.0f,
                   0.0f, 1.0f, 0.0f,
                   1.0f, 0.0f, 0.0f});
    pl.addTexCoords("uvs", ParameterList::InterpolationType::FaceVarying,
                    {0.0f, 0.0f,
                     1.0f, 0.0f,
                     0.0f, 1.0f});
    pl.addIntegerArray("faceshaders", {0});
    return pl;
}

ParameterList makeFaceNormalParams() {
    ParameterList pl;
    pl.addPoints("points", ParameterList::InterpolationType::Vertex,
                 {0.0f, 0.0f, 0.0f,
                  1.0f, 0.0f, 0.0f,
                  0.0f, 1.0f, 0.0f});
    pl.addIntegerArray("triangles", {0, 1, 2});
    pl.addVectors("normals", ParameterList::InterpolationType::Face,
                  {0.0f, 1.0f, 0.0f});
    return pl;
}

}  // namespace

int main() {
    TriangleMesh mesh;
    ParameterList pl = makeTriangleParams();
    require(mesh.update(pl, nullptr), "TriangleMesh update");
    require(mesh.getNumPoints() == 3, "TriangleMesh point count");
    require(mesh.getNumPrimitives() == 1, "TriangleMesh primitive count");
    require(close(mesh.getPrimitiveBound(0, 0), 0.0f), "TriangleMesh min x");
    require(close(mesh.getPrimitiveBound(0, 1), 1.0f), "TriangleMesh max x");
    require(close(mesh.getPrimitiveBound(0, 2), 0.0f), "TriangleMesh min y");
    require(close(mesh.getPrimitiveBound(0, 3), 1.0f), "TriangleMesh max y");

    auto bounds = mesh.getWorldBounds(nullptr);
    require(close(bounds->getBound(0), 0.0f) && close(bounds->getBound(1), 1.0f),
            "TriangleMesh world x bounds");
    require(close(bounds->getBound(2), 0.0f) && close(bounds->getBound(3), 1.0f),
            "TriangleMesh world y bounds");

    Ray hitRay(0.25f, 0.25f, -1.0f, 0.0f, 0.0f, 1.0f);
    IntersectionState hitState;
    hitState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    mesh.intersectPrimitive(hitRay, 0, hitState);
    require(hitState.hit(), "TriangleMesh hit");
    require(close(hitRay.getMax(), 1.0f), "TriangleMesh hit distance");
    require(close(hitState.u, 0.25f), "TriangleMesh hit barycentric u");
    require(close(hitState.v, 0.25f), "TriangleMesh hit barycentric v");

    Ray missRay(1.25f, 0.25f, -1.0f, 0.0f, 0.0f, 1.0f);
    IntersectionState missState;
    missState.current = reinterpret_cast<org::sunflow::core::Instance*>(0x1);
    mesh.intersectPrimitive(missRay, 0, missState);
    require(!missState.hit(), "TriangleMesh miss");

    auto meshForInstance = std::make_shared<TriangleMesh>();
    ParameterList instanceParams = makeTriangleParams();
    require(meshForInstance->update(instanceParams, nullptr), "TriangleMesh instance update");
    auto geometry = std::make_shared<org::sunflow::core::Geometry>(meshForInstance);
    auto instance = std::make_shared<org::sunflow::core::Instance>();
    auto shader0 = std::make_shared<TestShader>();
    auto shader1 = std::make_shared<TestShader>();
    instance->setGeometry(geometry);
    instance->addShader(shader0);
    instance->addShader(shader1);

    Ray shadeRay(0.25f, 0.25f, 1.0f, 0.0f, 0.0f, -1.0f);
    IntersectionState shadeIstate;
    instance->intersect(shadeRay, shadeIstate);
    require(shadeIstate.hit(), "TriangleMesh instance hit");
    auto shadeState = org::sunflow::core::ShadingState::createState(
        &shadeIstate, 0.0f, 0.0f, std::make_shared<Ray>(shadeRay), 0, nullptr);
    instance->prepareShadingState(*shadeState);
    require(close(shadeState->getPoint()->x, 0.25f), "TriangleMesh shading point x");
    require(close(shadeState->getPoint()->y, 0.25f), "TriangleMesh shading point y");
    require(close(shadeState->getPoint()->z, 0.0f), "TriangleMesh shading point z");
    require(close(shadeState->getNormal()->z, 1.0f), "TriangleMesh interpolated normal");
    require(close(shadeState->getGeoNormal()->z, 1.0f), "TriangleMesh geometric normal");
    require(close(shadeState->getUV()->x, 0.25f), "TriangleMesh interpolated uv x");
    require(close(shadeState->getUV()->y, 0.25f), "TriangleMesh interpolated uv y");
    require(shadeState->getShader() == shader1.get(), "TriangleMesh face shader binding");
    require(shadeState->getBasis() != nullptr, "TriangleMesh basis");

    TriangleMesh faceVaryingMesh;
    ParameterList faceVaryingParams = makeFaceVaryingParams();
    require(faceVaryingMesh.update(faceVaryingParams, nullptr), "TriangleMesh face-varying update");

    auto faceVaryingMeshPtr = std::make_shared<TriangleMesh>();
    ParameterList faceVaryingParamsForInstance = makeFaceVaryingParams();
    require(faceVaryingMeshPtr->update(faceVaryingParamsForInstance, nullptr),
            "TriangleMesh face-varying instance update");
    auto faceVaryingGeometry = std::make_shared<org::sunflow::core::Geometry>(faceVaryingMeshPtr);
    auto transformedInstance = std::make_shared<org::sunflow::core::Instance>();
    transformedInstance->setGeometry(faceVaryingGeometry);
    transformedInstance->addShader(shader0);
    transformedInstance->setTransform(
        *org::sunflow::math::Matrix4::translation(0.0f, 0.0f, 2.0f)
             ->multiply(*org::sunflow::math::Matrix4::rotateY(3.14159265f * 0.5f)));

    Ray transformedRay(2.0f, 0.25f, 1.75f, -1.0f, 0.0f, 0.0f);
    IntersectionState transformedIstate;
    transformedInstance->intersect(transformedRay, transformedIstate);
    require(transformedIstate.hit(), "TriangleMesh transformed instance hit");
    auto transformedState = org::sunflow::core::ShadingState::createState(
        &transformedIstate, 0.0f, 0.0f, std::make_shared<Ray>(transformedRay), 0, nullptr);
    transformedInstance->prepareShadingState(*transformedState);
    require(close(transformedState->getPoint()->x, 0.0f), "TriangleMesh transformed point x");
    require(close(transformedState->getPoint()->y, 0.25f), "TriangleMesh transformed point y");
    require(close(transformedState->getPoint()->z, 1.75f), "TriangleMesh transformed point z");
    require(close(transformedState->getNormal()->x, 0.816497f, 1.0e-4f),
            "TriangleMesh face-varying transformed normal x");
    require(close(transformedState->getNormal()->y, 0.408248f, 1.0e-4f),
            "TriangleMesh face-varying transformed normal y");
    require(close(transformedState->getNormal()->z, -0.408248f, 1.0e-4f),
            "TriangleMesh face-varying transformed normal z");
    require(close(transformedState->getGeoNormal()->x, 1.0f, 1.0e-4f),
            "TriangleMesh transformed geometric normal x");
    require(close(transformedState->getGeoNormal()->y, 0.0f, 1.0e-4f),
            "TriangleMesh transformed geometric normal y");
    require(close(transformedState->getGeoNormal()->z, 0.0f, 1.0e-4f),
            "TriangleMesh transformed geometric normal z");
    require(close(transformedState->getUV()->x, 0.25f), "TriangleMesh face-varying uv x");
    require(close(transformedState->getUV()->y, 0.25f), "TriangleMesh face-varying uv y");
    require(transformedState->getBasis() != nullptr, "TriangleMesh transformed basis");
    auto basisW = transformedState->getBasis()->transform(
        org::sunflow::math::Vector3(0.0f, 0.0f, 1.0f),
        std::make_shared<org::sunflow::math::Vector3>());
    require(close(basisW->x, transformedState->getNormal()->x, 1.0e-4f) &&
            close(basisW->y, transformedState->getNormal()->y, 1.0e-4f) &&
            close(basisW->z, transformedState->getNormal()->z, 1.0e-4f),
            "TriangleMesh basis w follows shading normal");

    auto faceNormalMesh = std::make_shared<TriangleMesh>();
    ParameterList faceNormalParams = makeFaceNormalParams();
    require(faceNormalMesh->update(faceNormalParams, nullptr), "TriangleMesh face-normal update");
    auto faceNormalGeometry = std::make_shared<org::sunflow::core::Geometry>(faceNormalMesh);
    auto faceNormalInstance = std::make_shared<org::sunflow::core::Instance>();
    faceNormalInstance->setGeometry(faceNormalGeometry);
    faceNormalInstance->addShader(shader0);
    Ray faceNormalRay(0.25f, 0.25f, 1.0f, 0.0f, 0.0f, -1.0f);
    IntersectionState faceNormalIstate;
    faceNormalInstance->intersect(faceNormalRay, faceNormalIstate);
    require(faceNormalIstate.hit(), "TriangleMesh face-normal instance hit");
    auto faceNormalState = org::sunflow::core::ShadingState::createState(
        &faceNormalIstate, 0.0f, 0.0f, std::make_shared<Ray>(faceNormalRay), 0, nullptr);
    faceNormalInstance->prepareShadingState(*faceNormalState);
    require(close(faceNormalState->getNormal()->x, 0.0f), "TriangleMesh face normals ignore x");
    require(close(faceNormalState->getNormal()->y, 0.0f), "TriangleMesh face normals ignore y");
    require(close(faceNormalState->getNormal()->z, 1.0f),
            "TriangleMesh face normals fall back to geometric normal");

    require(mesh.getBakingPrimitives() == nullptr, "TriangleMesh no baking primitives");
    return 0;
}
