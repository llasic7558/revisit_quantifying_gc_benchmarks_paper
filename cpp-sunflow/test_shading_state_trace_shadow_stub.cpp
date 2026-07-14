#include "core/shading_state.hpp"

#include "image/color.hpp"

namespace org { namespace sunflow { namespace core {

ColorPtr ShadingState::traceShadow(RayPtr ray) {
    (void) ray;
    return image::Color::black();
}

}}}  // namespace org::sunflow::core
