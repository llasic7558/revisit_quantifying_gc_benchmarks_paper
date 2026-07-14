#include "pinhole_lens.hpp"

#include <cmath>

namespace org { namespace sunflow { namespace core { namespace camera {

namespace {
constexpr float kPi = 3.14159265358979323846f;
}

PinholeLens::PinholeLens()
    : au_(0.0f), av_(0.0f), aspect_(1.0f), fov_(90.0f) {
    updateLens();
}

bool PinholeLens::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    fov_ = pl.getFloat("fov", fov_);
    aspect_ = pl.getFloat("aspect", aspect_);
    updateLens();
    return true;
}

void PinholeLens::updateLens() {
    au_ = std::tan((fov_ * 0.5f) * (kPi / 180.0f));
    av_ = au_ / aspect_;
}

RayPtr PinholeLens::getRay(float x, float y, int imageWidth, int imageHeight,
                           double lensX, double lensY, double time) {
    (void) lensX;
    (void) lensY;
    (void) time;
    float du = -au_ + ((2.0f * au_ * x) / (imageWidth - 1.0f));
    float dv = -av_ + ((2.0f * av_ * y) / (imageHeight - 1.0f));
    return std::make_shared<Ray>(0.0f, 0.0f, 0.0f, du, dv, -1.0f);
}

}}}}  // namespace org::sunflow::core::camera
