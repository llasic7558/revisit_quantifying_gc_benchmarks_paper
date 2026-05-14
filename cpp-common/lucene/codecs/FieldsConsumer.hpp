#pragma once

#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.FieldsConsumer.
// Abstract API that consumes terms, doc, freq, prox, offset and payloads postings.

namespace lucene::index {
class Fields;
}  // namespace lucene::index

namespace lucene::codecs {

class NormsProducer;
class MergeState;

class FieldsConsumer {
 public:
  virtual ~FieldsConsumer();

  /**
   * Write all fields, terms and postings. This the "pull" API, allowing you to
   * iterate more than once over the postings.
   */
  virtual void write(std::shared_ptr<lucene::index::Fields> fields,
                     std::shared_ptr<NormsProducer> norms) = 0;

  /**
   * Merges in the fields from the readers in mergeState.
   * The default implementation throws UnsupportedOperationException.
   * Implementations can override this method for more sophisticated merging.
   * Not required for Phase 4.
   */
  virtual void merge(std::shared_ptr<MergeState> mergeState,
                     std::shared_ptr<NormsProducer> norms);

  /** Close this fields consumer. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
