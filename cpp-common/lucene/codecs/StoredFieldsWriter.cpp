// Translation-unit anchor for StoredFieldsWriter vtable + default merge() body.
#include "StoredFieldsWriter.hpp"

#include "../IOException.hpp"
#include <memory>

namespace lucene::codecs {

StoredFieldsWriter::~StoredFieldsWriter() = default;

void StoredFieldsWriter::merge(std::shared_ptr<MergeState> /*mergeState*/) {
  throw lucene::UnsupportedOperationException("merge not in Phase 4");
}

}  // namespace lucene::codecs
