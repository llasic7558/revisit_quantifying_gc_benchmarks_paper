// Translation-unit anchor for NormsConsumer vtable + default merge() body.
#include "NormsConsumer.hpp"

#include "../IOException.hpp"
#include <memory>

namespace lucene::codecs {

NormsConsumer::~NormsConsumer() = default;

void NormsConsumer::merge(std::shared_ptr<MergeState> /*mergeState*/) {
  throw lucene::UnsupportedOperationException("merge not in Phase 4");
}

}  // namespace lucene::codecs
