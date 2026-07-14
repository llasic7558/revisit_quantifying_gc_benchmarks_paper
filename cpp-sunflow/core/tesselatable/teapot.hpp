#ifndef CPP_SUNFLOW_CORE_TESSELATABLE_TEAPOT_HPP
#define CPP_SUNFLOW_CORE_TESSELATABLE_TEAPOT_HPP

#include "bezier_mesh.hpp"

namespace org { namespace sunflow { namespace core { namespace tesselatable {

class Teapot final : public BezierMesh {
public:
    Teapot();
};

}}}}  // namespace org::sunflow::core::tesselatable

#endif
