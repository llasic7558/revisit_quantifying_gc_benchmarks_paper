#ifndef CPP_SUNFLOW_CORE_IMAGE_SAMPLER_HPP
#define CPP_SUNFLOW_CORE_IMAGE_SAMPLER_HPP

namespace org { namespace sunflow { namespace core {

class Display;
class Options;
class Scene;

class ImageSampler {
public:
    virtual ~ImageSampler() = default;

    virtual bool prepare(Options& options, Scene& scene, int width, int height) = 0;
    virtual void render(Display& display) = 0;
};

}}}  // namespace org::sunflow::core

#endif
