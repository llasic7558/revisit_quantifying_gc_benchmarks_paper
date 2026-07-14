#ifndef CPP_SUNFLOW_CORE_RENDERER_IMAGE_SAMPLE_HPP
#define CPP_SUNFLOW_CORE_RENDERER_IMAGE_SAMPLE_HPP

#include "../../image/color.hpp"

namespace org { namespace sunflow { namespace core {
class Instance;
class Shader;
class ShadingState;
}}}

namespace org { namespace sunflow { namespace core { namespace renderer {

class ImageSample {
public:
    ImageSample(float rx, float ry, int i);

    void set(ShadingState* state);
    void add(ShadingState* state);
    void scale(float s);
    bool processed() const;
    bool sampled() const;
    bool isDifferent(const ImageSample& sample, float thresh) const;

    static ImageSample& bilerp(ImageSample& result,
                               const ImageSample& i00,
                               const ImageSample& i01,
                               const ImageSample& i10,
                               const ImageSample& i11,
                               float dx,
                               float dy);

    float rx;
    float ry;
    int i;
    int n;
    image::Color c;
    float alpha;
    Instance* instance;
    Shader* shader;
    float nx;
    float ny;
    float nz;

private:
    bool hasColor_;
    void checkNanInf() const;
};

}}}}  // namespace org::sunflow::core::renderer

#endif
