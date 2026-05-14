#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexingChain.
//
// Concrete orchestrator that wires up:
//   - FreqProxTermsWriter (postings)
//   - StoredFieldsConsumer (stored fields)
//   - NormValuesWriter (per-field norms)
//   - Lucene94FieldInfosFormat (flush .fnm)
//
// Phase 5 simplifications:
//   - No deletes / BufferedUpdates.
//   - No DocValues outside norms (stub — throws if reached).
//   - No PointsField (stub — throws if reached).
//   - No term vectors (nextTermsHash_ is null).
//   - No sorting / Sorter.DocMap (null everywhere).
//   - Single-threaded (no synchronized).
//
// Phase 5 Task 13.

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <utility>

#include "FieldInfos.hpp"
#include "IndexOptions.hpp"

// Forward declarations
namespace lucene::analysis {
class Analyzer;
class TokenStream;
}  // namespace lucene::analysis

namespace lucene::store {
class Directory;
}  // namespace lucene::store

namespace lucene::document {
class Document;
}  // namespace lucene::document

namespace lucene::codecs {
struct SegmentWriteState;
}  // namespace lucene::codecs

namespace lucene::index {
class SegmentInfo;
class LiveIndexWriterConfig;
class FreqProxTermsWriter;
class StoredFieldsConsumer;
class NormValuesWriter;
class FieldInvertState;
class TermsHashPerField;
class IndexableField;
}  // namespace lucene::index

namespace lucene::util {
class Counter;
class ByteBlockPool;
}  // namespace lucene::util

namespace lucene::index {

class IndexingChain {
 public:
  /**
   * Construct an IndexingChain for a new segment.
   *
   * @param indexCreatedVersionMajor  major version of the index (e.g. 9)
   * @param segmentInfo               segment being built
   * @param directory                 directory to write files into
   * @param fieldInfosBuilder         accumulates FieldInfo across docs
   * @param indexWriterConfig         analyzer, similarity, etc.
   */
  IndexingChain(int32_t indexCreatedVersionMajor,
                std::shared_ptr<SegmentInfo> segmentInfo,
                std::shared_ptr<lucene::store::Directory> directory,
                std::shared_ptr<FieldInfos::Builder> fieldInfosBuilder,
                std::shared_ptr<LiveIndexWriterConfig> indexWriterConfig);

  ~IndexingChain();

  /**
   * Process a single document.
   * For each field: stored-field write, then (if indexed) token-loop inversion.
   *
   * @param docID   document ID (must be strictly increasing)
   * @param document document to index
   */
  void processDocument(int32_t docID, const lucene::document::Document& document);

  /**
   * Flush all buffered data to disk:
   *   1. storedFields (fdt/fdx/fdm)
   *   2. postings via FreqProxTermsWriter (tim/tip/tmd)
   *   3. norms (nvd/nvm) — written *before* postings so normsProducer is ready
   *   4. fieldInfos (fnm)
   *
   * @param state  SegmentWriteState carrying directory, segmentInfo, fieldInfos
   */
  void flush(lucene::codecs::SegmentWriteState& state);

  /** Abort: discard all buffered data without writing. */
  void abort();

  // =========================================================================
  // Test-only accessor
  // =========================================================================

  /**
   * Returns the TermsHashPerField for the named field, or nullptr if it has
   * not been seen yet in this segment.  Used by unit tests to inspect
   * in-memory postings state without flushing.
   */
  std::shared_ptr<TermsHashPerField> getTermsHashPerFieldForTesting(
      const std::string& fieldName) const;

 private:
  // =========================================================================
  // PerField — per-field state, mirrors Java IndexingChain.PerField inner class
  // =========================================================================
  struct PerField {
    std::string fieldName;
    int32_t indexCreatedVersionMajor;
    FieldInfo* fieldInfo = nullptr;  // non-null after initializeFieldInfo()

    // Inversion state (non-null iff the field is indexed)
    std::unique_ptr<FieldInvertState> invertState;
    std::shared_ptr<TermsHashPerField> termsHashPerField;

    // Norms writer (non-null iff field is indexed and has norms)
    std::unique_ptr<NormValuesWriter> norms;

    // Per-document flags
    int64_t fieldGen = -1;  // generation of the last document this field appeared in
    bool first = true;       // first occurrence in current document

    // Chained-hash-table next pointer
    PerField* next = nullptr;

    PerField(std::string name, int32_t createdVersionMajor)
        : fieldName(std::move(name)),
          indexCreatedVersionMajor(createdVersionMajor) {}

    /** Reset per-document state before indexing a new document. */
    void reset() {
      first = true;
    }

    /** Called after all tokens for this field in the current document are done. */
    void finish(int32_t docID, class IndexingChain& chain);
  };

  // =========================================================================
  // Private helpers
  // =========================================================================

  /** Look up or create a PerField for the given field name. */
  PerField* getOrAddPerField(const std::string& name);

  /** Look up a PerField by name without creating it.  Returns nullptr if absent. */
  PerField* getPerField(const std::string& name) const;

  /** Initialise the FieldInfo on first encounter of a field within a segment. */
  void initializeFieldInfo(PerField& pf, IndexableField& field);

  /** Index one field within one document.  Returns true if the field was indexed (postings). */
  bool processField(int32_t docID, IndexableField& field, PerField& pf);

  /** Token-loop: analyze field text → call termsHashPerField.add() per token. */
  void invertTokenStream(int32_t docID, IndexableField& field,
                         PerField& pf, bool first);

  /** Write norms for all indexed fields. */
  void writeNorms(lucene::codecs::SegmentWriteState& state);

  /** Resize fieldHash when load factor > 50%. */
  void rehash();

  // =========================================================================
  // State
  // =========================================================================

  int32_t indexCreatedVersionMajor_;
  std::shared_ptr<SegmentInfo> segmentInfo_;
  std::shared_ptr<lucene::store::Directory> directory_;
  std::shared_ptr<FieldInfos::Builder> fieldInfosBuilder_;
  std::shared_ptr<LiveIndexWriterConfig> config_;

  // Shared RAM counter (owned here; passed to subcomponents)
  std::shared_ptr<lucene::util::Counter> bytesUsed_;

  // Shared term-text byte pool (owned by FreqProxTermsWriter in Java; here we
  // create it explicitly and share it with the FreqProxTermsWriter)
  std::shared_ptr<lucene::util::ByteBlockPool> termBytePool_;

  // Primary TermsHash (FreqProxTermsWriter — writes postings)
  std::shared_ptr<FreqProxTermsWriter> freqProxTermsWriter_;

  // Stored-fields consumer
  std::unique_ptr<StoredFieldsConsumer> storedFieldsConsumer_;

  // Open-addressed hash table for PerField lookup (by field name)
  // Mirrors Java's fieldHash/hashMask pattern
  std::vector<PerField*> fieldHash_;
  int32_t hashMask_ = 1;
  int32_t totalFieldCount_ = 0;

  // All PerField objects (owned here for lifetime management)
  std::vector<std::unique_ptr<PerField>> allFields_;

  // Per-document scratch: fields seen in the current document
  std::vector<PerField*> docFields_;

  // Generation counter to detect first occurrence per document
  int64_t nextFieldGen_ = 0;

  // maxDoc seen — updated in processDocument
  int32_t maxDocSeen_ = 0;
};

}  // namespace lucene::index
