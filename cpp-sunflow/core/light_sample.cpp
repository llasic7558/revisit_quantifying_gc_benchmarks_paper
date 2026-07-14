#include "forward.hpp"

#include "ray.hpp"
#include "shading_state.hpp"
#include "../image/color.hpp"
#include "../math/vector3.hpp"

namespace org { namespace sunflow { namespace core {

LightSample::LightSample()
    : shadowDiffuse(),
      shadowSpecular(),
      shadowRay(),
      directionX(0.0f), directionY(0.0f), directionZ(0.0f),
      diffuseR(0.0f), diffuseG(0.0f), diffuseB(0.0f),
      specularR(0.0f), specularG(0.0f), specularB(0.0f),
      dotNL(0.0f), distance(0.0f), valid(false) {}

void LightSample::setDirection(float x, float y, float z, float dist) {
    directionX = x;
    directionY = y;
    directionZ = z;
    distance = dist;
}

void LightSample::setShadowRay(RayPtr ray) {
    shadowRay = std::move(ray);
    if (shadowRay) {
        setDirection(shadowRay->dx, shadowRay->dy, shadowRay->dz, shadowRay->getMax());
    }
}

void LightSample::setRadiance(float dr, float dg, float db, float sr, float sg, float sb) {
    shadowDiffuse = std::make_shared<image::Color>(dr, dg, db);
    shadowSpecular = std::make_shared<image::Color>(sr, sg, sb);
    diffuseR = dr;
    diffuseG = dg;
    diffuseB = db;
    specularR = sr;
    specularG = sg;
    specularB = sb;
    valid = isValid();
}

void LightSample::setRadiance(const image::Color& diffuse, const image::Color& specular) {
    setRadiance(diffuse.getR(), diffuse.getG(), diffuse.getB(),
                specular.getR(), specular.getG(), specular.getB());
}

void LightSample::traceShadow(ShadingState& state) {
    if (!shadowRay || !shadowDiffuse || !shadowSpecular) {
        valid = false;
        return;
    }
    auto opacity = state.traceShadow(shadowRay);
    if (opacity) {
        shadowDiffuse = image::Color::blend(*shadowDiffuse, image::Color(0.0f), *opacity, shadowDiffuse);
        shadowSpecular = image::Color::blend(*shadowSpecular, image::Color(0.0f), *opacity, shadowSpecular);
    }
    diffuseR = shadowDiffuse->getR();
    diffuseG = shadowDiffuse->getG();
    diffuseB = shadowDiffuse->getB();
    specularR = shadowSpecular->getR();
    specularG = shadowSpecular->getG();
    specularB = shadowSpecular->getB();
    if (shadowRay) {
        distance = shadowRay->getMax();
    }
    valid = isValid();
}

bool LightSample::isValid() const {
    return shadowDiffuse && shadowSpecular && shadowRay;
}

float LightSample::dot(const math::Vector3& n) const {
    return dot(n.x, n.y, n.z);
}

float LightSample::dot(float nx, float ny, float nz) const {
    return directionX * nx + directionY * ny + directionZ * nz;
}

}}}  // namespace org::sunflow::core
