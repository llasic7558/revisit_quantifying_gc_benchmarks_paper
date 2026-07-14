#include "options.hpp"

namespace org { namespace sunflow { namespace core {

bool Options::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    copyFrom(pl);
    return true;
}

}}}  // namespace org::sunflow::core
