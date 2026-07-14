#ifndef CPP_SUNFLOW_CORE_PRIMITIVE_TRIANGLE_MESH_LIGHT_HPP
#define CPP_SUNFLOW_CORE_PRIMITIVE_TRIANGLE_MESH_LIGHT_HPP

#include "triangle_mesh.hpp"
#include "../../image/color.hpp"

namespace org { namespace sunflow { namespace core { namespace primitive {

class TriangleMeshLight final : public TriangleMesh, public LightSource, public Shader {
public:
    TriangleMeshLight();

    bool update(ParameterList& pl, SunflowAPI* api) override;
    void getSamples(ShadingState& state) override;
    int getNumSamples() const override;
    image::Color getPower() const override;
    void getPhoton(double randX1,
                   double randY1,
                   double randX2,
                   double randY2,
                   math::Point3& point,
                   math::Vector3& direction,
                   image::Color& power) const override;
    ColorPtr getRadiance(ShadingState& state) override;
    void scatterPhoton(ShadingState& state, ColorPtr power) override;

    const image::Color& radiance() const;
    float totalArea() const;
    int sampleCount() const;
    void getSamplesForPrimitive(ShadingState& state, int primID);
    image::Color getPowerForPrimitive(int primID) const;
    void getPhotonForPrimitive(int primID,
                               double randX1,
                               double randY1,
                               double randX2,
                               double randY2,
                               math::Point3& point,
                               math::Vector3& direction,
                               image::Color& power) const;

private:
    image::Color radiance_;
    int samples_;
    float totalArea_;

    void updateArea();
};

class TriangleMeshLightSource final : public LightSource {
public:
    TriangleMeshLightSource(std::shared_ptr<TriangleMeshLight> light, int primID);

    bool update(ParameterList& pl, SunflowAPI* api) override;
    void getSamples(ShadingState& state) override;
    int getNumSamples() const override;
    image::Color getPower() const override;
    void getPhoton(double randX1,
                   double randY1,
                   double randX2,
                   double randY2,
                   math::Point3& point,
                   math::Vector3& direction,
                   image::Color& power) const override;

private:
    std::shared_ptr<TriangleMeshLight> light_;
    int primID_;
};

}}}}  // namespace org::sunflow::core::primitive

#endif
