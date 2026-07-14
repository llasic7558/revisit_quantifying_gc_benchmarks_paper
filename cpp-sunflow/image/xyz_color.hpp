#ifndef CPP_SUNFLOW_IMAGE_XYZ_COLOR_HPP
#define CPP_SUNFLOW_IMAGE_XYZ_COLOR_HPP

#include <string>

namespace org { namespace sunflow { namespace image {

class XYZColor {
public:
    XYZColor();
    XYZColor(float X_, float Y_, float Z_);

    float getX() const { return X_; }
    float getY() const { return Y_; }
    float getZ() const { return Z_; }

    XYZColor& mul(float s);
    void normalize();
    std::string toString() const;

private:
    float X_;
    float Y_;
    float Z_;
};

}}}  // namespace org::sunflow::image

#endif
