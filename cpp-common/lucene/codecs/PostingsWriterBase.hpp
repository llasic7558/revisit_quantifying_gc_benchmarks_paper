#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.PostingsWriterBase.
// Abstract base class that plugs into term dictionaries and handles writing
// postings (doc ids, frequencies, positions, payloads, offsets).
//
// Phase 4 Task 4.

#include <memory>

namespace lucene::store {
class IndexOutput;
class DataOutput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
class TermsEnum;
}  // namespace lucene::index

namespace lucene::util {
class FixedBitSet;
}  // namespace lucene::util

namespace lucene {
class BytesRef;
}  // namespace lucene

namespace lucene::codecs {

struct SegmentWriteState;
class BlockTermState;
class NormsProducer;

/**
 * Abstract base for components that encode postings data into term dictionaries.
 *
 * Mirrors org.apache.lucene.codecs.PostingsWriterBase.
 *
 * @lucene.experimental
 */
class PostingsWriterBase {
 public:
  PostingsWriterBase() = default;
  virtual ~PostingsWriterBase();

  /**
   * Called once after startup, before any terms have been added.
   * Implementations typically write a header to the provided termsOut.
   */
  virtual void init(lucene::store::IndexOutput& termsOut,
                    const SegmentWriteState& state) = 0;

  /**
   * Write all postings for one term; use the provided TermsEnum to pull a
   * PostingsEnum. This method must not re-position the TermsEnum. It must set
   * the bit in docsSeen for every docID written. Returns null if no docs were
   * written (terms dict will skip the term).
   */
  virtual std::shared_ptr<BlockTermState> writeTerm(
      const lucene::BytesRef& term,
      lucene::index::TermsEnum& termsEnum,
      lucene::util::FixedBitSet& docsSeen,
      NormsProducer* norms) = 0;

  /**
   * Encode metadata as longs and bytes. absolute controls whether the current
   * term is delta-encoded relative to the latest term. Elements are typically
   * file pointers (monotonically increasing); out is used for generic
   * non-monotonic bytes.
   */
  virtual void encodeTerm(lucene::store::DataOutput& out,
                          const lucene::index::FieldInfo& fieldInfo,
                          const BlockTermState& state,
                          bool absolute) = 0;

  /**
   * Sets the current field for writing.
   */
  virtual void setField(const lucene::index::FieldInfo& fieldInfo) = 0;

  /** Release all resources held by this writer. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
