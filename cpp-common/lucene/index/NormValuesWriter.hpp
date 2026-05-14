#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.NormValuesWriter.
//
// Accumulates per-document norm values (1 byte each).
// On flush, creates an in-memory NormsProducer shim and calls
// Lucene90NormsConsumer::addNormsField to serialize norms into .nvd/.nvm files.
//
// Phase 5 Task 10.

#include <cstdint>
#include <memory>
#include <vector>
#include <stdexcept>

namespace lucene::util {
class Counter;
}  // namespace lucene::util

namespace lucene::index {
class FieldInfo;
}  // namespace lucene::index

namespace lucene::codecs {
struct SegmentWriteState;
class NormsConsumer;
}  // namespace lucene::codecs

namespace lucene::index {

class NormValuesWriter {
 public:
  /**
   * Creates a new NormValuesWriter.
   *
   * @param fieldInfo the FieldInfo describing the field (should have norms enabled)
   * @param bytesUsed Counter to track RAM usage
   */
  NormValuesWriter(const FieldInfo& fieldInfo, std::shared_ptr<lucene::util::Counter> bytesUsed);

  ~NormValuesWriter();

  /**
   * Add a norm value for the given document.
   * Documents must be added in order (docID strictly increasing).
   *
   * @param docID document ID (must be >= 0 and > last docID)
   * @param value norm value (typically 0-255 for 1-byte norms)
   * @throws std::invalid_argument if docID <= lastDocID
   */
  void addValue(int32_t docID, int64_t value);

  /**
   * Called at segment finish time. Currently a no-op.
   * Provided for API compatibility with Java NormValuesWriter.
   *
   * @param maxDoc maximum document ID
   */
  void finish(int32_t maxDoc);

  /**
   * Flush accumulated norm values to disk via the Lucene90NormsConsumer.
   * Creates an in-memory NormsProducer shim and calls normsConsumer.addNormsField(...).
   *
   * @param state SegmentWriteState (ignored in Phase 5; used by consumer)
   * @param normsConsumer the NormsConsumer to write to
   * @throws std::runtime_error on I/O or consistency errors
   */
  void flush(lucene::codecs::SegmentWriteState& state,
             lucene::codecs::NormsConsumer& normsConsumer);

 private:
  const FieldInfo& fieldInfo_;
  std::shared_ptr<lucene::util::Counter> bytesUsed_;
  std::vector<int64_t> values_;  // One per docID, sparse filled
  int32_t lastDocID_ = -1;
};

}  // namespace lucene::index
