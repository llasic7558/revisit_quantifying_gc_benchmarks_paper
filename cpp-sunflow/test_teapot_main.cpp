#include "core/tesselatable/teapot.hpp"
#include "core/parameter_list.hpp"
#include "core/primitive/triangle_mesh.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

using org::sunflow::core::ParameterList;
using org::sunflow::core::primitive::TriangleMesh;
using org::sunflow::core::tesselatable::Teapot;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    Teapot teapot;
    ParameterList params;
    require(teapot.update(params, nullptr), "Teapot update");
    require(teapot.patchCount() == 32, "Teapot patch count");
    require(teapot.subdivisions() == 8, "Teapot default subdivisions");

    auto primitiveList = teapot.tesselate();
    auto mesh = std::dynamic_pointer_cast<TriangleMesh>(primitiveList);
    require(mesh != nullptr, "Teapot tessellates to TriangleMesh");
    require(mesh->getNumPoints() == 32 * 9 * 9, "Teapot vertex count");
    require(mesh->getNumPrimitives() == 32 * 8 * 8 * 2, "Teapot triangle count");

    auto bounds = teapot.getWorldBounds(nullptr);
    require(close(bounds->getBound(0), -120.0f), "Teapot min x");
    require(close(bounds->getBound(1), 141.0f), "Teapot max x");
    require(close(bounds->getBound(2), -80.0f), "Teapot min y");
    require(close(bounds->getBound(3), 80.0f), "Teapot max y");
    require(close(bounds->getBound(4), 0.0f), "Teapot min z");
    require(close(bounds->getBound(5), 120.0f), "Teapot max z");

    Teapot coarse;
    ParameterList coarseParams;
    coarseParams.addInteger("subdivs", 1);
    require(coarse.update(coarseParams, nullptr), "Coarse Teapot update");
    auto coarseMesh = std::dynamic_pointer_cast<TriangleMesh>(coarse.tesselate());
    require(coarseMesh != nullptr, "Coarse Teapot tessellation");
    require(coarseMesh->getNumPoints() == 32 * 2 * 2, "Coarse Teapot vertex count");
    require(coarseMesh->getNumPrimitives() == 32 * 2, "Coarse Teapot triangle count");

    Teapot invalid;
    ParameterList invalidParams;
    invalidParams.addInteger("subdivs", 0);
    require(!invalid.update(invalidParams, nullptr), "Invalid Teapot subdivision rejected");
    return 0;
}
