#ifndef CPP_SUNFLOW_CORE_GI_INSTANT_GI_HPP
#define CPP_SUNFLOW_CORE_GI_INSTANT_GI_HPP

#include "gi_engine.hpp"

#include "../../image/color.hpp"
#include "../../math/point3.hpp"
#include "../../math/vector3.hpp"

#include <vector>

namespace org { namespace sunflow { namespace core {

class Options;

namespace gi {

class InstantGI final : public GIEngine {
public:
    explicit InstantGI(Options& options);

    struct PointLight {
        math::Point3 p;
        math::Vector3 n;
        image::Color power;
    };

    bool init(Scene& scene, LightServer& server) override;
    ColorPtr getGlobalRadiance(ShadingState& state) override;
    ColorPtr getIrradiance(ShadingState& state, const image::Color& diffuse) override;

    int samples() const;
    int sets() const;
    int biasSamples() const;
    float c() const;
    std::size_t virtualLightCount() const;
    const std::vector<PointLight>& virtualLightSet(std::size_t set) const;

private:
    int samples_;
    int sets_;
    int biasSamples_;
    float c_;
    std::vector<std::vector<PointLight>> virtualLights_;

    bool buildPhotonVirtualLights(Scene& scene, LightServer& server);
};

}}}}  // namespace org::sunflow::core::gi

#endif
