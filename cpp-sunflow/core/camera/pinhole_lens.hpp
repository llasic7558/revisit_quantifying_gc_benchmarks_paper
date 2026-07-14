#ifndef CPP_SUNFLOW_CORE_CAMERA_PINHOLE_LENS_HPP
#define CPP_SUNFLOW_CORE_CAMERA_PINHOLE_LENS_HPP

#include "../camera.hpp"

namespace org { namespace sunflow { namespace core { namespace camera {

class PinholeLens final : public CameraLens {
public:
    PinholeLens();

    bool update(ParameterList& pl, SunflowAPI* api) override;
    RayPtr getRay(float x, float y, int imageWidth, int imageHeight,
                  double lensX, double lensY, double time) override;

    float au() const { return au_; }
    float av() const { return av_; }

private:
    float au_;
    float av_;
    float aspect_;
    float fov_;

    void updateLens();
};

}}}}  // namespace org::sunflow::core::camera

#endif
