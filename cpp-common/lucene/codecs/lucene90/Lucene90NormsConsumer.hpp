#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90NormsConsumer.
//
// Writer for Lucene90NormsFormat.
// Writes per-document norms into .nvd (data) + .nvm (metadata) files.
//
// Phase 4 restriction: dense norms path only. Sparse path throws
// UnsupportedOperationException if encountered (matching Phase 2 reader).

#include <cstdint>
#include <memory>
#include <string>

#include "../NormsConsumer.hpp"

namespace lucene::store {
class IndexOutput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
class NumericDocValues;
}  // namespace lucene::index

namespace lucene::codecs {
struct SegmentWriteState;
class NormsProducer;
}  // namespace lucene::codecs

namespace lucene::codecs::lucene90 {

class Lucene90NormsConsumer : public lucene::codecs::NormsConsumer {
 public:
  /**
   * Creates a new Lucene90NormsConsumer.
   * Opens the .nvm (metadata) and .nvd (data) files for writing.
   *
   * @param state segment write state
   * @param dataCodec codec name for .nvd file
   * @param dataExtension extension for .nvd file
   * @param metaCodec codec name for .nvm file
   * @param metaExtension extension for .nvm file
   * @throws IOException if an I/O error occurred.
   */
  Lucene90NormsConsumer(const lucene::codecs::SegmentWriteState& state,
                        const std::string& dataCodec,
                        const std::string& dataExtension,
                        const std::string& metaCodec,
                        const std::string& metaExtension);

  ~Lucene90NormsConsumer() override;

  /**
   * Writes normalization values for a field.
   * Determines the best fixed-width encoding (0, 1, 2, 4, or 8 bytes per value)
   * based on the min/max values encountered.
   *
   * Dense path: all documents have norms.
   * Sparse path: throws UnsupportedOperationException (Phase 4 restriction).
   *
   * @param field field information
   * @param normsProducer NormsProducer providing norm values
   * @throws IOException on I/O error
   * @throws UnsupportedOperationException for sparse norms
   */
  void addNormsField(const lucene::index::FieldInfo& field,
                     std::shared_ptr<lucene::codecs::NormsProducer> normsProducer) override;

  /**
   * Closes the metadata and data files.
   * Writes EOF marker, checksums, and final footer.
   *
   * @throws IOException on I/O error.
   */
  void close() override;

 private:
  std::shared_ptr<lucene::store::IndexOutput> data_;
  std::shared_ptr<lucene::store::IndexOutput> meta_;
  int32_t maxDoc_;

  /**
   * Determines the number of bytes needed per norm value.
   * Returns 0 for constants (min == max), else 1, 2, 4, or 8.
   */
  static int8_t numBytesPerValue(int64_t min, int64_t max);

  /**
   * Writes all norm values to the data file.
   * Iterates through the NumericDocValues and writes each value
   * with the specified byte width.
   *
   * @param values iterator over all norm values
   * @param numBytesPerValue 1, 2, 4, or 8
   * @param out output stream for data
   * @throws IOException on I/O error
   */
  static void writeValues(std::shared_ptr<lucene::index::NumericDocValues> values,
                          int8_t numBytesPerValue,
                          lucene::store::IndexOutput& out);
};

}  // namespace lucene::codecs::lucene90
