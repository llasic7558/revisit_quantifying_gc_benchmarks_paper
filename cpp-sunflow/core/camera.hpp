#ifndef CPP_SUNFLOW_CORE_CAMERA_HPP
#define CPP_SUNFLOW_CORE_CAMERA_HPP

#include "../math/matrix4.hpp"
#include "../math/point3.hpp"
#include "forward.hpp"
#include "parameter_list.hpp"
#include "ray.hpp"

#include <memory>
#include <optional>
#include <vector>

namespace org { namespace sunflow { namespace core {

class CameraLens : public RenderObject {
public:
    ~CameraLens() override = default;
    virtual RayPtr getRay(float x, float y, int imageWidth, int imageHeight,
                          double lensX, double lensY, double time) = 0;
};

class Camera final : public RenderObject {
public:
    explicit Camera(std::shared_ptr<CameraLens> lens);

    bool update(ParameterList& pl, SunflowAPI* api) override;
    RayPtr getRay(float x, float y, int imageWidth, int imageHeight,
                  double lensX, double lensY, double time);
    RayPtr getRay(const math::Point3& p);
    const math::Matrix4& getCameraToWorld() const;
    const math::Matrix4& getWorldToCamera() const;

private:
    std::shared_ptr<CameraLens> lens_;
    std::vector<std::optional<math::Matrix4>> c2w_;
    std::vector<std::optional<math::Matrix4>> w2c_;

    bool updateCameraMatrix(int index, ParameterList& pl);
};

}}}  // namespace org::sunflow::core

#endif
