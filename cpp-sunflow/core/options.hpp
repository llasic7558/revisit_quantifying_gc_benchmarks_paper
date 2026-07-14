#ifndef CPP_SUNFLOW_CORE_OPTIONS_HPP
#define CPP_SUNFLOW_CORE_OPTIONS_HPP

#include "forward.hpp"
#include "parameter_list.hpp"

namespace org { namespace sunflow { namespace core {

// Mirrors org.sunflow.core.Options: a render object that stores renderer
// options as a ParameterList.
class Options final : public ParameterList, public RenderObject {
public:
    bool update(ParameterList& pl, SunflowAPI* api) override;
};

}}}  // namespace org::sunflow::core

#endif
