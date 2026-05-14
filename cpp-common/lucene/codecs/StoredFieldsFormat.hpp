#pragma once

#include <memory>

#include "../store/IOContext.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.StoredFieldsFormat.
// Controls the format of stored fields.
// Read-side only: fieldsWriter (write) is deferred to Phase 4.

namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::index {
class SegmentInfo;
class FieldInfos;
}  // namespace lucene::index

namespace lucene::codecs {

class StoredFieldsReader;

class StoredFieldsFormat {
 public:
  virtual ~StoredFieldsFormat() = default;

  /**
   * Returns a StoredFieldsReader to load stored fields.
   */
  virtual std::shared_ptr<StoredFieldsReader> fieldsReader(
      lucene::store::Directory& directory,
      const lucene::index::SegmentInfo& si,
      const lucene::index::FieldInfos& fn,
      const lucene::store::IOContext& context) = 0;
};

}  // namespace lucene::codecs
