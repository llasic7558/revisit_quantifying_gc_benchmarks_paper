#include "camera.hpp"

#include "../math/ortho_normal_basis.hpp"
#include "../math/vector3.hpp"

#include <algorithm>
#include <cstdio>

namespace org { namespace sunflow { namespace core {

Camera::Camera(std::shared_ptr<CameraLens> lens)
    : lens_(std::move(lens)), c2w_(1), w2c_(1) {}

bool Camera::update(ParameterList& pl, SunflowAPI* api) {
    int n = pl.getInt("transform.steps", 0);
    if (n <= 0) {
        if (!updateCameraMatrix(-1, pl)) {
            return false;
        }
    } else {
        c2w_.assign(static_cast<std::size_t>(n), std::nullopt);
        for (int i = 0; i < n; ++i) {
            if (!updateCameraMatrix(i, pl)) {
                std::fprintf(stderr, "Camera matrix for step %d was not specified!\n", i + 1);
                return false;
            }
        }
    }

    w2c_.assign(c2w_.size(), std::nullopt);
    for (std::size_t i = 0; i < c2w_.size(); ++i) {
        if (c2w_[i].has_value()) {
            auto inverse = c2w_[i]->inverse();
            if (!inverse) {
                std::fprintf(stderr, "Camera matrix is not invertible\n");
                return false;
            }
            w2c_[i] = *inverse;
        }
    }
    return lens_ ? lens_->update(pl, api) : false;
}

bool Camera::updateCameraMatrix(int index, ParameterList& pl) {
    char offset[32];
    if (index < 0) {
        offset[0] = '\0';
    } else {
        std::snprintf(offset, sizeof(offset), "[%d]", index);
    }
    int targetIndex = index < 0 ? 0 : index;

    std::string transformName = std::string("transform") + offset;
    if (pl.hasParameter(transformName)) {
        c2w_[static_cast<std::size_t>(targetIndex)] =
            pl.getMatrix(transformName, math::Matrix4::IDENTITY);
        return true;
    }

    std::string eyeName = std::string("eye") + offset;
    std::string targetName = std::string("target") + offset;
    std::string upName = std::string("up") + offset;
    if (pl.hasParameter(eyeName) && pl.hasParameter(targetName) && pl.hasParameter(upName)) {
        math::Point3 eye = pl.getPoint(eyeName, math::Point3());
        math::Point3 target = pl.getPoint(targetName, math::Point3());
        math::Vector3 up = pl.getVector(upName, math::Vector3());
        auto w = math::Point3::sub(eye, target, std::make_shared<math::Vector3>());
        auto basis = math::OrthoNormalBasis::makeFromWV(*w, up);
        auto matrix = math::Matrix4::fromBasis(*basis);
        c2w_[static_cast<std::size_t>(targetIndex)] =
            *math::Matrix4::translation(eye.x, eye.y, eye.z)->multiply(*matrix);
        return true;
    }
    return offset[0] == '\0';
}

RayPtr Camera::getRay(float x, float y, int imageWidth, int imageHeight,
                      double lensX, double lensY, double time) {
    RayPtr r = lens_ ? lens_->getRay(x, y, imageWidth, imageHeight, lensX, lensY, time) : nullptr;
    if (!r) {
        return nullptr;
    }
    if (c2w_.size() == 1) {
        if (c2w_[0].has_value()) {
            r = r->transform(*c2w_[0]);
        }
    } else {
        double nt = time * static_cast<double>(c2w_.size() - 1);
        int idx0 = static_cast<int>(nt);
        int idx1 = std::min(idx0 + 1, static_cast<int>(c2w_.size() - 1));
        auto blended = math::Matrix4::blend(*c2w_[static_cast<std::size_t>(idx0)],
                                            *c2w_[static_cast<std::size_t>(idx1)],
                                            static_cast<float>(nt - idx0));
        r = r->transform(*blended);
    }
    r->normalize();
    return r;
}

RayPtr Camera::getRay(const math::Point3& p) {
    math::Point3 origin(0.0f, 0.0f, 0.0f);
    if (!c2w_.empty() && c2w_[0].has_value()) {
        origin = *c2w_[0]->transformP(origin);
    }
    return std::make_shared<Ray>(origin, p);
}

const math::Matrix4& Camera::getCameraToWorld() const {
    return (!c2w_.empty() && c2w_[0].has_value()) ? *c2w_[0] : math::Matrix4::IDENTITY;
}

const math::Matrix4& Camera::getWorldToCamera() const {
    return (!w2c_.empty() && w2c_[0].has_value()) ? *w2c_[0] : math::Matrix4::IDENTITY;
}

}}}  // namespace org::sunflow::core
