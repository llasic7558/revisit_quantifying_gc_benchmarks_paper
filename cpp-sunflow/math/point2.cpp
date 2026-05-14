#include "point2.hpp"

namespace org { namespace sunflow { namespace math {

Point2::Point2() : x(0.0f), y(0.0f) {}
Point2::Point2(float x_, float y_) : x(x_), y(y_) {}
Point2::Point2(const Point2& other) : x(other.x), y(other.y) {}

Point2& Point2::set(float x_, float y_) {
    x = x_; y = y_;
    return *this;
}
Point2& Point2::set(const Point2& other) {
    x = other.x; y = other.y;
    return *this;
}

}}}  // namespace org::sunflow::math
