#ifndef CPP_SUNFLOW_CORE_SHADER_MIRROR_SHADER_HPP
#define CPP_SUNFLOW_CORE_SHADER_MIRROR_SHADER_HPP

#include "../../render_object_map.hpp"
#include "../../image/color.hpp"

namespace org { namespace sunflow { namespace core { namespace shader {

class MirrorShader final : public Shader {
public:
    MirrorShader();
    explicit MirrorShader(const image::Color& color);

    bool update(ParameterList& pl, SunflowAPI* api) override;
    ColorPtr getRadiance(ShadingState& state) override;
    void scatterPhoton(ShadingState& state, ColorPtr power) override;

    const image::Color& color() const;

private:
    image::Color color_;
};

}}}}  // namespace org::sunflow::core::shader

#endif
