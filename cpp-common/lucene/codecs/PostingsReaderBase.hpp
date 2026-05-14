#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.PostingsReaderBase.
// Abstract base for postings readers.  The concrete Lucene90PostingsReader
// subclass comes in Phase 2 Task 14; the inner enum classes
// (BlockDocsEnum / EverythingEnum) come in Task 15.
//
// Phase 2 Task 14.

#include <memory>
#include <stdexcept>

namespace lucene::store {
class IndexInput;
class DataInput;
}  // namespace lucene::store

namespace lucene::index {
class FieldInfo;
}  // namespace lucene::index

namespace lucene::codecs {

struct SegmentReadState;
class BlockTermState;

/**
 * Abstract base class for components that decode postings data
 * (doc ids, frequencies, positions, payloads, offsets).
 *
 * The core terms dictionaries (BlockTreeTermsReader) interact with a single
 * instance of this class to manage creation of postings iterators.
 *
 * @lucene.experimental
 */
class PostingsReaderBase {
 public:
  PostingsReaderBase() = default;
  virtual ~PostingsReaderBase() = default;

  /**
   * Perform any initialization, such as reading and verifying the header
   * from the provided terms-dictionary IndexInput.
   */
  virtual void init(lucene::store::IndexInput& termsIn,
                    const SegmentReadState& state) = 0;

  /** Return a newly-created empty term state. */
  virtual std::unique_ptr<BlockTermState> newTermState() = 0;

  /**
   * Decode metadata for the next term.
   *
   * @param in        the terms-dictionary DataInput to read from
   * @param fieldInfo describes the field whose term we are decoding
   * @param state     the BlockTermState to populate (must be an
   *                  IntBlockTermState when this is Lucene90PostingsReader)
   * @param absolute  if true, reset accumulated file-pointer deltas to 0
   */
  virtual void decodeTerm(lucene::store::DataInput& in,
                          const lucene::index::FieldInfo& fieldInfo,
                          BlockTermState& state,
                          bool absolute) = 0;

  /**
   * Return a PostingsEnum for the given term state.
   *
   * NOTE: postings() and impacts() are deferred to Task 15
   *       (BlockDocsEnum / EverythingEnum inner classes).
   * Implementations MUST throw std::runtime_error or return nullptr
   * until Task 15 is complete.
   */
  // PostingsEnum* postings(...) — see concrete class; deferred to Task 15.

  /**
   * Verify the integrity of any underlying files opened by this reader.
   * May be I/O-intensive (checksum verification).
   */
  virtual void checkIntegrity() = 0;

  /** Release all resources held by this reader. */
  virtual void close() = 0;
};

}  // namespace lucene::codecs
