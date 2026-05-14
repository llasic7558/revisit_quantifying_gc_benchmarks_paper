#pragma once

#include <memory>

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.NormsProducer.
// Abstract API that produces field normalization values.

namespace lucene::index {
class FieldInfo;
class NumericDocValues;
}  // namespace lucene::index

namespace lucene::codecs {

class NormsProducer : public std::enable_shared_from_this<NormsProducer> {
 public:
  virtual ~NormsProducer() = default;

  /**
   * Returns NumericDocValues for this field.
   * The returned instance need not be thread-safe.
   * Behavior is undefined if the field doesn't have norms enabled.
   * Return value is never null.
   */
  virtual std::shared_ptr<lucene::index::NumericDocValues> getNorms(
      const lucene::index::FieldInfo& field) = 0;

  /**
   * Checks consistency of this producer.
   * Note: may be costly in terms of I/O.
   */
  virtual void checkIntegrity() = 0;

  /**
   * Returns an instance optimized for merging.
   * The default implementation returns this.
   */
  virtual std::shared_ptr<NormsProducer> getMergeInstance() {
    return shared_from_this();
  }

  /** Close this norms producer. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
