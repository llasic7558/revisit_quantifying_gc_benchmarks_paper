#pragma once

#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.NormsConsumer.
// Abstract API that consumes normalization values.
// Concrete implementations write norms into the index in a specific format.

namespace lucene::index {
class FieldInfo;
}  // namespace lucene::index

namespace lucene::codecs {

class NormsProducer;
class MergeState;

class NormsConsumer {
 public:
  virtual ~NormsConsumer();

  /**
   * Writes normalization values for a field.
   * The implementation iterates over the provided NormsProducer
   * to obtain per-document norm values.
   *
   * @param field field information
   * @param normsProducer NormsProducer of the numeric norm values
   * @throws IOException if an I/O error occurred.
   */
  virtual void addNormsField(const lucene::index::FieldInfo& field,
                             std::shared_ptr<NormsProducer> normsProducer) = 0;

  /**
   * Merges in the fields from the readers in mergeState.
   * The default implementation throws UnsupportedOperationException.
   * Not required for Phase 4.
   */
  virtual void merge(std::shared_ptr<MergeState> mergeState);

  /** Close this norms consumer. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
