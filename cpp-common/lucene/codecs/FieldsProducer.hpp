#pragma once

#include <memory>

#include "../index/Fields.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.FieldsProducer.
// Abstract API that produces terms, doc, freq, prox, offset and payloads postings.
// Extends Fields and is Closeable.

namespace lucene::codecs {

class FieldsProducer : public lucene::index::Fields,
                       public std::enable_shared_from_this<FieldsProducer> {
 public:
  virtual ~FieldsProducer() = default;

  /** Close this fields producer. */
  virtual void close() = 0;

  /**
   * Checks consistency of this reader.
   * Note: may be costly in terms of I/O (e.g. checksum verification).
   */
  virtual void checkIntegrity() = 0;

  /**
   * Returns an instance optimized for merging.
   * The default implementation returns this.
   */
  virtual std::shared_ptr<FieldsProducer> getMergeInstance() {
    return shared_from_this();
  }
};

}  // namespace lucene::codecs
