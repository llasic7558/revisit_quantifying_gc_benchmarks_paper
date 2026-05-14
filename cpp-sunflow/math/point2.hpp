#ifndef CPP_SUNFLOW_MATH_POINT2_HPP
#define CPP_SUNFLOW_MATH_POINT2_HPP

#include "../sunflow_types.hpp"

namespace org { namespace sunflow { namespace math {

// Mirrors org.sunflow.math.Point2.
//
// Public x/y fields like the Java original. Setters return *this and never
// allocate; the only way to allocate a Point2 is via std::make_shared<Point2>.
class Point2 {
public:
    float x, y;

    Point2();
    Point2(float x_, float y_);
    Point2(const Point2& other);

    Point2& set(float x_, float y_);
    Point2& set(const Point2& other);
};

}}}  // namespace org::sunflow::math

#endif
