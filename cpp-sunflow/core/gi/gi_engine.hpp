#ifndef CPP_SUNFLOW_CORE_GI_GI_ENGINE_HPP
#define CPP_SUNFLOW_CORE_GI_GI_ENGINE_HPP

#include "../../sunflow_types.hpp"

namespace org { namespace sunflow { namespace core {

class Scene;
class ShadingState;
class LightServer;

namespace gi {

class GIEngine {
public:
    virtual ~GIEngine() = default;

    virtual bool init(Scene& scene, LightServer& server) = 0;
    virtual ColorPtr getGlobalRadiance(ShadingState& state) = 0;
    virtual ColorPtr getIrradiance(ShadingState& state, const image::Color& diffuse) = 0;
};

}}}}  // namespace org::sunflow::core::gi

#endif
