#ifndef CPP_SUNFLOW_MATH_BOUNDING_BOX_HPP
#define CPP_SUNFLOW_MATH_BOUNDING_BOX_HPP

#include "../sunflow_types.hpp"
#include "point3.hpp"
#include "vector3.hpp"

#include <string>

namespace org { namespace sunflow { namespace math {

// Mirrors org.sunflow.math.BoundingBox.
class BoundingBox {
public:
    BoundingBox();
    explicit BoundingBox(const BoundingBox& b);
    explicit BoundingBox(const Point3& p);
    BoundingBox(float x, float y, float z);
    explicit BoundingBox(float size);

    Point3& getMinimum();
    const Point3& getMinimum() const;
    Point3& getMaximum();
    const Point3& getMaximum() const;

    Point3Ptr getCenter() const;
    Point3Ptr getCorner(int i) const;
    float getBound(int i) const;
    Vector3Ptr getExtents() const;
    float getArea() const;
    float getVolume() const;

    void enlargeUlps();
    bool isEmpty() const;
    bool intersects(const BoundingBox* b) const;
    bool intersects(const BoundingBox& b) const;
    bool contains(const Point3* p) const;
    bool contains(const Point3& p) const;
    bool contains(float x, float y, float z) const;
    void include(const Point3* p);
    void include(const Point3& p);
    void include(float x, float y, float z);
    void include(const BoundingBox* b);
    void include(const BoundingBox& b);

    std::string toString() const;

private:
    Point3 minimum;
    Point3 maximum;
};

}}}  // namespace org::sunflow::math

#endif
