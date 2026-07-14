#ifndef CPP_SUNFLOW_CORE_SHADER_DIFFUSE_SHADER_HPP
#define CPP_SUNFLOW_CORE_SHADER_DIFFUSE_SHADER_HPP

#include "../../render_object_map.hpp"
#include "../../image/color.hpp"

namespace org { namespace sunflow { namespace core { namespace shader {

class DiffuseShader final : public Shader {
public:
    DiffuseShader();
    explicit DiffuseShader(const image::Color& diffuse);

    bool update(ParameterList& pl, SunflowAPI* api) override;
    ColorPtr getRadiance(ShadingState& state) override;
    void scatterPhoton(ShadingState& state, ColorPtr power) override;
    bool storesPhotons() const override;

    const image::Color& diffuse() const;

private:
    image::Color diffuse_;
};

}}}}  // namespace org::sunflow::core::shader

#endif
