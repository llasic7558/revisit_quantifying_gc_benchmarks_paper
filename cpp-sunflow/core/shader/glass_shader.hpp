#ifndef CPP_SUNFLOW_CORE_SHADER_GLASS_SHADER_HPP
#define CPP_SUNFLOW_CORE_SHADER_GLASS_SHADER_HPP

#include "../../render_object_map.hpp"
#include "../../image/color.hpp"

namespace org { namespace sunflow { namespace core { namespace shader {

class GlassShader final : public Shader {
public:
    GlassShader();

    bool update(ParameterList& pl, SunflowAPI* api) override;
    ColorPtr getRadiance(ShadingState& state) override;
    void scatterPhoton(ShadingState& state, ColorPtr power) override;

    float eta() const;
    float f0() const;
    const image::Color& color() const;
    float absorbtionDistance() const;
    const image::Color& absorbtionColor() const;

private:
    float eta_;
    float f0_;
    image::Color color_;
    float absorbtionDistance_;
    image::Color absorbtionColor_;
};

}}}}  // namespace org::sunflow::core::shader

#endif
