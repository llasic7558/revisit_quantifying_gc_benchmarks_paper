#include "core/camera.hpp"
#include "core/camera/pinhole_lens.hpp"

#include <cmath>
#include <iostream>

using org::sunflow::core::Camera;
using org::sunflow::core::ParameterList;
using org::sunflow::core::camera::PinholeLens;
using org::sunflow::math::Point3;
using org::sunflow::math::Vector3;

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    ParameterList lensParams;
    lensParams.addFloat("fov", 90.0f);
    lensParams.addFloat("aspect", 1.0f);

    PinholeLens lens;
    require(lens.update(lensParams, nullptr), "lens update");
    require(close(lens.au(), 1.0f), "lens au");
    require(close(lens.av(), 1.0f), "lens av");

    auto r00 = lens.getRay(0.0f, 0.0f, 3, 3, 0.0, 0.0, 0.0);
    require(close(r00->dx, -0.57735026f) &&
            close(r00->dy, -0.57735026f) &&
            close(r00->dz, -0.57735026f), "pinhole corner ray");
    auto center = lens.getRay(1.0f, 1.0f, 3, 3, 0.0, 0.0, 0.0);
    require(close(center->dx, 0.0f) && close(center->dy, 0.0f) && close(center->dz, -1.0f),
            "pinhole center ray");

    auto camera = std::make_shared<Camera>(std::make_shared<PinholeLens>());
    ParameterList cameraParams;
    cameraParams.addPoints("eye", ParameterList::InterpolationType::None, {0.0f, 0.0f, -600.0f});
    cameraParams.addPoints("target", ParameterList::InterpolationType::None, {0.0f, 0.0f, 0.0f});
    cameraParams.addVectors("up", ParameterList::InterpolationType::None, {0.0f, 1.0f, 0.0f});
    cameraParams.addFloat("fov", 90.0f);
    require(camera->update(cameraParams, nullptr), "camera update eye target up");

    auto ray = camera->getRay(1.0f, 1.0f, 3, 3, 0.0, 0.0, 0.0);
    require(close(ray->ox, 0.0f) && close(ray->oy, 0.0f) && close(ray->oz, -600.0f),
            "camera ray origin");
    require(close(ray->dx, 0.0f) && close(ray->dy, 0.0f) && close(ray->dz, 1.0f),
            "camera ray direction");

    auto pointRay = camera->getRay(Point3(0.0f, 0.0f, 0.0f));
    require(close(pointRay->oz, -600.0f) && close(pointRay->dz, 1.0f), "camera point ray");
    require(close(camera->getCameraToWorld().at(2, 3), -600.0f), "camera c2w translation");

    ParameterList motionParams;
    motionParams.addInteger("transform.steps", 2);
    motionParams.addMatrices("transform[0]", ParameterList::InterpolationType::None,
                             {1, 0, 0, 0,
                              0, 1, 0, 0,
                              0, 0, 1, 0,
                              0, 0, 0, 1});
    motionParams.addMatrices("transform[1]", ParameterList::InterpolationType::None,
                             {1, 0, 0, 10,
                              0, 1, 0, 0,
                              0, 0, 1, 0,
                              0, 0, 0, 1});
    require(camera->update(motionParams, nullptr), "camera motion update");
    auto motionRay = camera->getRay(1.0f, 1.0f, 3, 3, 0.0, 0.0, 0.5);
    require(close(motionRay->ox, 5.0f), "camera motion blend origin");

    return 0;
}
