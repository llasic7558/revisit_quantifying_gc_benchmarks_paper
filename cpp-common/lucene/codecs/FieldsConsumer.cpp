// Translation-unit anchor for FieldsConsumer vtable + default merge() body.
#include "FieldsConsumer.hpp"

#include "../IOException.hpp"
#include <memory>

namespace lucene::codecs {

FieldsConsumer::~FieldsConsumer() = default;

void FieldsConsumer::merge(std::shared_ptr<MergeState> /*mergeState*/,
                           std::shared_ptr<NormsProducer> /*norms*/) {
  throw lucene::UnsupportedOperationException("merge not in Phase 4");
}

}  // namespace lucene::codecs
